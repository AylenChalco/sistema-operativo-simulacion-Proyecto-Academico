#include "conexiones_ks.h"
#include "io_ks.h"
#include "planificador.h"
#include "mutex.h"
#include <errno.h>

extern t_log* logger;

t_list* cpus_conectadas;
t_list* ios_conectadas;
pthread_mutex_t mutex_cpus = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_ios  = PTHREAD_MUTEX_INITIALIZER;

pthread_cond_t  cond_cpu_libre       = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex_cond_cpu_libre = PTHREAD_MUTEX_INITIALIZER;

static void enviar_mem_alloc_guardado(t_proceso* proceso);
static bool intentar_reanudar_mem_alloc(t_proceso* proceso);
static bool intentar_reanudar_mem_alloc_en_cpu(int fd_cpu);

static const char* io_tipo_to_string(t_io_tipo tipo) {
    switch (tipo) {
        case IO_STDIN:
            return "STDIN";
        case IO_STDOUT:
            return "STDOUT";
        case IO_SLEEP:
            return "SLEEP";
        default:
            return "INVALID";
    }
}

static bool enviar_todo_cpu(int fd, const void* datos, size_t tamanio) {
    const char* cursor = datos;
    size_t total_enviado = 0;

    while (total_enviado < tamanio) {
        ssize_t enviados = send(fd, cursor + total_enviado, tamanio - total_enviado, MSG_NOSIGNAL);
        if (enviados < 0) {
            if (errno == EINTR) continue;
            return false;
        }

        if (enviados == 0) return false;

        total_enviado += (size_t) enviados;
    }

    return true;
}

bool enviar_mensaje_cpu_bajo_mutex_cpus(t_cpu_conectada* cpu, t_msg_tipo mensaje, const void* payload, size_t payload_size) {
    if (cpu == NULL) return false;
    
    if (payload_size > 0 && payload == NULL) return false;

    pthread_mutex_lock(&cpu->mutex_envio);
    bool resultado = enviar_todo_cpu(cpu->fd, &mensaje, sizeof(t_msg_tipo));

    if (resultado && payload_size > 0) {
        resultado = enviar_todo_cpu(cpu->fd, payload, payload_size);
    }
    pthread_mutex_unlock(&cpu->mutex_envio);

    return resultado;
}

bool enviar_mensaje_cpu(int fd_cpu, t_msg_tipo mensaje, const void* payload, size_t payload_size) {
    bool resultado = false;

    pthread_mutex_lock(&mutex_cpus);

    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

        if (cpu->fd == fd_cpu) {
            resultado = enviar_mensaje_cpu_bajo_mutex_cpus(cpu, mensaje, payload, payload_size);
            break;
        }
    }
    pthread_mutex_unlock(&mutex_cpus);

    return resultado;
}

void conexiones_init() {
    cpus_conectadas = list_create();
    ios_conectadas  = list_create();
}

void* atender_conexion(void* arg) {
    int fd_cliente = *(int*)arg;
    free(arg);

    t_msg_tipo tipo;
    if (recibir_handshake(fd_cliente, &tipo, logger) < 0) {
        close(fd_cliente);
        return NULL;
    }

    int* fd_guardado = malloc(sizeof(int));
    *fd_guardado = fd_cliente;

    switch (tipo) {
        case MSG_HANDSHAKE_CPU:{
            t_msg_tipo respuesta = MSG_OK;
            if (enviar_confirmacion(fd_cliente, respuesta, logger) < 0) {
                log_warning(logger, "No se pudo responder handshake a CPU - FD: %d", fd_cliente);
                close(fd_cliente);
                free(fd_guardado);
                return NULL;
            }

             uint32_t id_cpu;
            recv(fd_cliente, &id_cpu, sizeof(uint32_t), MSG_WAITALL);

            t_cpu_conectada* cpu = malloc(sizeof(t_cpu_conectada));
            cpu->fd      = fd_cliente;
            cpu->id      = id_cpu;
            cpu->ocupada = false;
            cpu->interrupcion_pendiente = false;
            cpu->desalojo_compactacion_pendiente = false;
            cpu->desalojo_prioridad_pendiente = false;
            cpu->esperando_respuesta_memoria = false;
            pthread_mutex_init(&cpu->mutex_envio, NULL);


            pthread_mutex_lock(&mutex_cpus);
            list_add(cpus_conectadas, cpu);
            pthread_mutex_unlock(&mutex_cpus);

            free(fd_guardado);  

            log_info(logger, "## CPU %d Conectada - FD: %d", id_cpu, fd_cliente);

            pthread_mutex_lock(&mutex_cond_cpu_libre);
            pthread_cond_signal(&cond_cpu_libre);
            pthread_mutex_unlock(&mutex_cond_cpu_libre);

            atender_cpu(fd_cliente, id_cpu);
            close(fd_cliente);
            return NULL;
        }
        case MSG_HANDSHAKE_IO: {
            t_msg_tipo respuesta = MSG_OK;
            if (enviar_confirmacion(fd_cliente, respuesta, logger) < 0) {
                log_warning(logger, "No se pudo responder handshake a IO - FD: %d", fd_cliente);
                close(fd_cliente);
                free(fd_guardado);
                return NULL;
            }

            t_io_tipo tipo;
            recv(fd_cliente, &tipo, sizeof(t_io_tipo), MSG_WAITALL);
            log_info(logger, "## IO %s Conectada - FD: %d", io_tipo_to_string(tipo), fd_cliente);

            io_agregar(fd_cliente, tipo);  // o como se llame en tu codigo
            atender_io(fd_cliente, tipo);  // queda escuchando hasta que la IO se desconecte

            close(fd_cliente);
            return NULL;
        }

           
        default:
            log_warning(logger, "Conexion desconocida - FD: %d", fd_cliente);
            enviar_confirmacion(fd_cliente, MSG_RECHAZADO, logger);
            close(fd_cliente);
            free(fd_guardado);
            return NULL;
    }
    return NULL;
}

void conexiones_destroy() {
    list_destroy_and_destroy_elements(cpus_conectadas, free);
    list_destroy_and_destroy_elements(ios_conectadas, free);
}

static void remover_cpu(int fd_cpu) {
    pthread_mutex_lock(&mutex_cpus);

    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

        if (cpu->fd == fd_cpu) {
            list_remove(cpus_conectadas, i);
            pthread_mutex_destroy(&cpu->mutex_envio);//destruyo mutex de ese cpu
            free(cpu);
            break;
        }
    }

    pthread_mutex_unlock(&mutex_cpus);
}

void atender_cpu(int fd_cliente, uint32_t id_cpu) {
    while (1) {
        t_msg_codigo op;
        int bytes = recv(fd_cliente, &op, sizeof(t_msg_codigo), MSG_WAITALL);
        if (bytes <= 0) {
            log_info(logger, "## CPU %d desconectada", id_cpu);
            remover_cpu(fd_cliente);
            return;
        }

        switch (op) {

            // [string path][uint32 prioridad]
            case MSG_INIT_PROC: {
                uint32_t size;
                recv(fd_cliente, &size, sizeof(uint32_t), MSG_WAITALL);

                t_buffer* buffer = buffer_create(size);

                recv(fd_cliente, buffer->stream, size, MSG_WAITALL);

                char* path = buffer_read_string(buffer);
                uint32_t prioridad = buffer_read_uint32(buffer);

                buffer_destroy(buffer);

                t_proceso* padre = NULL;
                pthread_mutex_lock(&mutex_exec);
                    for (int i = 0; i < list_size(lista_exec); i++) {
                        t_proceso* p = list_get(lista_exec, i);
                        if (p->fd_cpu == fd_cliente) { padre = p; break; }
                    }
                pthread_mutex_unlock(&mutex_exec);

                if (padre != NULL)
                    log_info(logger, "## (%d) - Solicitó syscall: INIT_PROC", padre->pid);


                t_proceso* nuevo = proceso_crear(prioridad, path);

                t_paquete* p_km = paquete_create(MSG_CREAR_PROCESO);
                buffer_add_uint32(p_km->buffer, nuevo->pid);
                buffer_add_string(p_km->buffer, nuevo->path);
                paquete_enviar(p_km, fd_kernel_memory);
                paquete_destroy(p_km);

                pthread_mutex_lock(&mutex_new);
                queue_push(cola_new, nuevo);
                pthread_mutex_unlock(&mutex_new);

                pthread_mutex_lock(&mutex_cond_new);
                pthread_cond_signal(&cond_new);
                pthread_mutex_unlock(&mutex_cond_new);

                //paquete_destroy(paquete);
                free(path);

                if (padre != NULL) continuar_en_misma_cpu(padre);
                
                break;
            }

            // [uint32 pid]
            case MSG_EXIT: {
                uint32_t pid;
                recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                finalizar_proceso(pid, "EXIT");
                break;
            }

            // [uint32 pid]
            case MSG_SEG_FAULT: {
                uint32_t pid;
                recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                finalizar_proceso(pid, "SEG_FAULT");
                break;
            }

            // [uint32 pid][string nombre]
            case MSG_MUTEX_CREATE: {
                // El opcode ya fue leído antes del switch
                t_buffer* buffer = buffer_recibir(fd_cliente);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir el payload de MUTEX_CREATE");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                char* nombre = buffer_read_string(buffer);

                buffer_destroy(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso != NULL) {
                    log_info(logger, "## (%d) - Solicitó syscall: MUTEX_CREATE", pid);
                    mutex_create(proceso, nombre);
                    continuar_en_misma_cpu(proceso);
                }

                free(nombre);
                break;
            }

            // [uint32 pid][string nombre]
            case MSG_MUTEX_LOCK: {
                // El opcode ya fue leído antes del switch
                t_buffer* buffer = buffer_recibir(fd_cliente);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir el payload de MUTEX_LOCK");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                char* nombre = buffer_read_string(buffer);

                buffer_destroy(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso != NULL) {
                    log_info(logger, "## (%d) - Solicitó syscall: MUTEX_LOCK", pid);
                    mutex_lock(proceso, nombre);
                    continuar_en_misma_cpu(proceso);
                }

                free(nombre);
                break;
            }

            // [uint32 pid][string nombre]
            case MSG_MUTEX_UNLOCK: {
                t_buffer* buffer = buffer_recibir(fd_cliente);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir el payload de MUTEX_UNLOCK");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                char* nombre = buffer_read_string(buffer);

                buffer_destroy(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso != NULL) {
                    log_info(logger, "## (%d) - Solicitó syscall: MUTEX_UNLOCK", pid);
                    mutex_unlock(proceso, nombre);
                    continuar_en_misma_cpu(proceso);
                }

                free(nombre);
                break;
            }

            // [uint32 pid][uint32 tiempo_ms]
            case MSG_IO_SLEEP: {
                t_buffer* buffer = buffer_recibir(fd_cliente); // No uso paquete_recibir() porque el opcode ya fue leído antes del switch.

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir payload de syscall SLEEP");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                uint32_t tiempo = buffer_read_uint32(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso != NULL) {
                    log_info(logger, "## (%d) - Solicitó syscall: IO_SLEEP", pid);
                    bloquear_proceso(proceso);
                    enviar_sleep_a_io(pid, tiempo);
                }

                buffer_destroy(buffer);
                break;
            }


            // [uint32 pid][uint32 dir_logica][uint32 tamano]
            case MSG_IO_STDIN: {
                t_buffer* buffer = buffer_recibir(fd_cliente);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir payload de syscall STDIN");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                uint32_t dir_logica = buffer_read_uint32(buffer);
                uint32_t tamano = buffer_read_uint32(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso != NULL) {
                    log_info(logger, "## (%d) - Solicitó syscall: IO_STDIN", pid);

                    // Se guardan los datos necesarios para escribir en memoria cuando la interfaz STDIN devuelva el contenido leído.
                    proceso->io_pendiente = IO_PENDIENTE_STDIN;
                    proceso->direccion_io = dir_logica;
                    proceso->tamanio_io = tamano;

                    bloquear_proceso(proceso);

                    if (enviar_stdin_a_io(pid, dir_logica, tamano) < 0) {
                        log_error(logger, "No se pudo enviar STDIN a IO para el PID %u", pid);
                    }
                }

                buffer_destroy(buffer);
                break;
            }

            // [uint32 pid][uint32 dir_logica][uint32 tamano]
            case MSG_IO_STDOUT: {
                t_buffer* buffer = buffer_recibir(fd_cliente);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir payload de syscall STDOUT");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                uint32_t dir_logica = buffer_read_uint32(buffer);
                uint32_t tamano = buffer_read_uint32(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso != NULL) {
                    log_info(logger, "## (%d) - Solicitó syscall: IO_STDOUT", pid);
                    bloquear_proceso(proceso);

                    if (solicitar_lectura_stdout_a_km(pid, dir_logica, tamano) < 0) {
                        log_error(logger, "No se pudo solicitar a Kernel Memory la lectura para STDOUT del PID %u", pid);
                    }
                }

                buffer_destroy(buffer);
                break;
            }

            // [uint32 pid][uint32 id_segmento][uint32 tamano]
            case MSG_MEM_ALLOC: {
                t_buffer* buffer = buffer_recibir(fd_cliente);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir payload de MEM_ALLOC");
                    break;
                }

                uint32_t pid    = buffer_read_uint32(buffer);
                uint32_t id_seg = buffer_read_uint32(buffer);
                uint32_t tamano = buffer_read_uint32(buffer);

                log_info(logger, "## (%d) - Solicitó syscall: MEM_ALLOC", pid);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso == NULL) {
                    log_error(logger, "No se encontró el proceso %u para atender MEM_ALLOC", pid);
                    buffer_destroy(buffer);
                    break;
                }

                proceso->mem_alloc_pendiente = true;
                proceso->mem_alloc_solicitud_en_curso = true;
                proceso->mem_alloc_id_segmento = id_seg;
                proceso->mem_alloc_tamanio = tamano;

                bloquear_proceso_por_memoria(proceso); //MEM_ALLOC debe conservar la CPU original por eso no uso bloquear_proceso()
                enviar_mem_alloc_guardado(proceso);

                buffer_destroy(buffer);
                break;
            }

            // [uint32 pid][uint32 id_segmento]
            case MSG_MEM_FREE: {
                t_buffer* buffer = buffer_recibir(fd_cliente);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir payload de MEM_FREE");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                uint32_t id_seg = buffer_read_uint32(buffer);

                log_info(logger, "## (%d) - Solicitó syscall: MEM_FREE", pid);

                t_proceso* proceso = buscar_proceso_por_pid(pid);
                if (proceso == NULL) {
                    log_error(logger, "No se encontró el proceso %u para atender MEM_FREE", pid);
                    buffer_destroy(buffer);
                    break;
                }

                bloquear_proceso_por_memoria(proceso);//MEM_FREE debe conservar la CPU original por eso no uso bloquear_proceso()

                t_paquete* p_km = paquete_create(MSG_MEM_FREE);
                buffer_add_uint32(p_km->buffer, pid);
                buffer_add_uint32(p_km->buffer, id_seg);

                paquete_enviar(p_km, fd_kernel_memory);
                paquete_destroy(p_km);

                buffer_destroy(buffer);

                break;
            }
            // [uint32 pid]
            case MSG_INTERRUPCION: {
                uint32_t pid;
                uint32_t motivo;

                recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(fd_cliente, &motivo, sizeof(uint32_t), MSG_WAITALL);

                bool es_desalojo_compactacion = false;
                bool es_desalojo_prioridad = false;

                pthread_mutex_lock(&mutex_cpus);

                for (int i = 0; i < list_size(cpus_conectadas); i++) {
                    t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

                    if (cpu->fd == fd_cliente) {
                        es_desalojo_compactacion = cpu->desalojo_compactacion_pendiente;
                        es_desalojo_prioridad = cpu->desalojo_prioridad_pendiente;
                        cpu->interrupcion_pendiente = false;
                        cpu->desalojo_compactacion_pendiente = false;
                        cpu->desalojo_prioridad_pendiente = false; 
                        break;
                    }
                }

                pthread_mutex_unlock(&mutex_cpus);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso != NULL) {
                     if (es_desalojo_compactacion) {
                        log_info(logger, "## (%u) - Desalojado por compactacion", pid);
                    } else if (es_desalojo_prioridad) {
                    } else {
                        log_info(logger, "## (%u) - Desalojado por fin de quantum", pid);
                    }
                    
                    //El proceso deja de estar ejecutando solamente después de que la CPU confirma el desalojo.
                    pthread_mutex_lock(&mutex_exec);
                    list_remove_element(lista_exec, proceso);
                    pthread_mutex_unlock(&mutex_exec);

                    proceso_transicion(proceso, READY);
                    proceso->fd_cpu = -1;

                    t_algoritmo algoritmo_activo = obtener_algoritmo();

                    pthread_mutex_lock(&mutex_ready);

                    if (algoritmo_activo == CMN) {
                        t_queue* cola = list_get(colas_multinivel, proceso->prioridad);

                        if (es_desalojo_compactacion) {
                            list_add_in_index(cola->elements, 0, proceso);
                        } else {
                            queue_push(cola, proceso);
                        }
                    } else {
                        if (es_desalojo_compactacion) {//P. desalojados por compactación van al principio de Ready
                            list_add_in_index(cola_ready->elements, 0, proceso);
                        } else {
                            queue_push(cola_ready, proceso);
                        }
                    }

                    pthread_mutex_unlock(&mutex_ready);
                } else {
                    log_error(logger, "No se encontro el proceso %u devuelto por la CPU %u", pid, id_cpu);
                }

                liberar_cpu(fd_cliente);

                if (es_desalojo_compactacion) {
                    pthread_mutex_lock(&mutex_desalojos_compactacion);

                    if (desalojos_compactacion_pendientes > 0) desalojos_compactacion_pendientes--;

                    if (desalojos_compactacion_pendientes == 0) {//Despierta al hilo que está esperando dentro de iniciar_compactacion()
                        pthread_cond_signal(&cond_desalojos_compactacion);
                    }

                    pthread_mutex_unlock(&mutex_desalojos_compactacion);

                } else {
                    pthread_mutex_lock(&mutex_cond_ready);
                    pthread_cond_signal(&cond_ready);
                    pthread_mutex_unlock(&mutex_cond_ready);
                }

                break;
            }
            default:
                log_warning(logger, "## CPU %d - codigo desconocido: %d", id_cpu, op);
                break;
        
        }
    }
}

t_cpu_conectada* buscar_cpu_libre() {
    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);
        if (!cpu->ocupada && !cpu->esperando_respuesta_memoria) return cpu;
    }
    return NULL;
}

void liberar_cpu(int fd_cpu) {
    pthread_mutex_lock(&mutex_cpus);

    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

        if (cpu->fd == fd_cpu) {
            cpu->ocupada = false;
            cpu->esperando_respuesta_memoria = false;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_cpus);

    /* Una operación de memoria finalizada tiene prioridad para volver
     a la misma CPU que realizó originalmente la syscall */
    if (intentar_reanudar_mem_alloc_en_cpu(fd_cpu)) return;

    pthread_mutex_lock(&mutex_cond_cpu_libre);
    pthread_cond_signal(&cond_cpu_libre);
    pthread_mutex_unlock(&mutex_cond_cpu_libre);
}

static void liberar_cpu_de_mem_alloc_pendiente(t_proceso* proceso) {
    if (proceso == NULL || proceso->fd_cpu == -1) {
        return;
    }

    int fd_cpu = proceso->fd_cpu;

    proceso->fd_cpu_memoria = fd_cpu;
    proceso->fd_cpu = -1;

    liberar_cpu(fd_cpu);
}

static bool intentar_reanudar_mem_alloc(t_proceso* proceso) {
    if (proceso == NULL || !proceso->mem_alloc_listo_para_reanudar || proceso->fd_cpu_memoria == -1) {
        return false;
    }
    int fd_cpu = proceso->fd_cpu_memoria;
    bool cpu_reservada = false;

    pthread_mutex_lock(&mutex_cpus);

    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

        if (cpu->fd == fd_cpu && !cpu->ocupada && !cpu->esperando_respuesta_memoria) {

            cpu->ocupada = true;
            cpu->esperando_respuesta_memoria = false;
            cpu_reservada = true;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_cpus);

    if (!cpu_reservada) return false;

    proceso->fd_cpu = fd_cpu;

    return reanudar_proceso_en_misma_cpu(proceso);
}

static bool intentar_reanudar_mem_alloc_en_cpu(int fd_cpu) {
    t_proceso* proceso = NULL;

    pthread_mutex_lock(&mutex_block);

    for (int i = 0; i < list_size(lista_block); i++) {
        t_proceso* candidato = list_get(lista_block, i);

        if (candidato->mem_alloc_listo_para_reanudar && candidato->fd_cpu_memoria == fd_cpu) {
            proceso = candidato;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_block);

    if (proceso == NULL) return false;

    return intentar_reanudar_mem_alloc(proceso);
}

static void despertar_planificador_mediano(void) {
    pthread_mutex_lock(&mutex_cond_memoria);
    evento_memoria_pendiente = true;
    pthread_cond_signal(&cond_memoria);
    pthread_mutex_unlock(&mutex_cond_memoria);
}

static void enviar_mem_alloc_guardado(t_proceso* proceso) {
    t_paquete* paquete = paquete_create(MSG_MEM_ALLOC);

    buffer_add_uint32(paquete->buffer, proceso->pid);
    buffer_add_uint32(paquete->buffer, proceso->mem_alloc_id_segmento);
    buffer_add_uint32(paquete->buffer, proceso->mem_alloc_tamanio);

    paquete_enviar(paquete, fd_kernel_memory);
    paquete_destroy(paquete);
}

static bool reintentar_mem_alloc_pendientes(void) {
    bool se_envio_reintento = false;

    pthread_mutex_lock(&mutex_block);

    for (int i = 0; i < list_size(lista_block); i++) {
        t_proceso* proceso = list_get(lista_block, i);

        if (!proceso->mem_alloc_pendiente ||proceso->mem_alloc_solicitud_en_curso) continue;

        proceso->mem_alloc_solicitud_en_curso = true;

        log_info(logger, "## (%u) - Reintentando MEM_ALLOC - Segmento: %u - Tamaño: %u",
            proceso->pid, proceso->mem_alloc_id_segmento, proceso->mem_alloc_tamanio);

        enviar_mem_alloc_guardado(proceso);
        se_envio_reintento = true;
    }

    pthread_mutex_unlock(&mutex_block);
    return se_envio_reintento;
}

void* atender_km(void* arg) {
    while (1) {
        t_msg_codigo op;
        int bytes = recv(fd_kernel_memory, &op, sizeof(t_msg_codigo), MSG_WAITALL);
        if (bytes <= 0) {
            log_error(logger, "## Kernel Memory desconectado");
            return NULL;
        }

        switch (op) {

            // KM avisa que necesita compactar
            case MSG_INICIAR_COMPACTACION: {
                iniciar_compactacion();
                t_msg_tipo respuesta = MSG_DESALOJO_CONFIRMADO;
                send(fd_kernel_memory, &respuesta, sizeof(t_msg_tipo), 0);
                break;
            }

            case MSG_MEM_ALLOC:
            case MSG_MEM_FREE: {
                t_buffer* buffer = buffer_recibir(fd_kernel_memory);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir la respuesta de Kernel Memory");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                uint32_t resultado = buffer_read_uint32(buffer);

                buffer_destroy(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso == NULL) {
                    log_error(logger, "No se encontró el proceso %u al recibir la respuesta de Kernel Memory", pid);
                    break;
                }

                if (op == MSG_MEM_ALLOC) {
                    bool cpu_todavia_reservada = proceso->fd_cpu != -1;

                    pthread_mutex_lock(&mutex_block);

                    proceso->mem_alloc_solicitud_en_curso = false;

                    if (resultado == 1) {
                        proceso->mem_alloc_pendiente = false;
                        proceso->mem_alloc_id_segmento = 0;
                        proceso->mem_alloc_tamanio = 0;
                    }

                    pthread_mutex_unlock(&mutex_block);

                    if (resultado == 1) {
                        log_info(logger, "## (%u) - Operación MEM_ALLOC finalizada correctamente", pid);

                        if (cpu_todavia_reservada) {
                            if (!reanudar_proceso_en_misma_cpu(proceso)) {
                                log_error(logger, "No se pudo devolver el proceso %u a la CPU que realizó MEM_ALLOC", pid);
                            }
                        } else {
                            proceso->mem_alloc_listo_para_reanudar = true;

                            if (!intentar_reanudar_mem_alloc(proceso)) {
                                log_info(logger, "## (%u) - MEM_ALLOC finalizó y espera que se libere su CPU original", pid);
                            }
                        }
                    } else {
                        log_warning(logger, "## (%u) - MEM_ALLOC queda pendiente por falta de memoria", pid);
                         // La CPU no puede permanecer reservada indefinidamente
                        if (cpu_todavia_reservada) {
                            liberar_cpu_de_mem_alloc_pendiente(proceso);
                        }
                    }
                } else {
                    if (resultado == 1) {
                        log_info(logger, "## (%u) - Operación MEM_FREE finalizada correctamente", pid);

                        if (!reanudar_proceso_en_misma_cpu(proceso)) {
                            log_error(logger, "No se pudo devolver el proceso %u a la CPU que realizó MEM_FREE", pid);
                        }
                    } else {
                        log_warning(logger, "## (%u) - Kernel Memory rechazó la operación MEM_FREE", pid);
                        
                        //Aunque la operación haya sido rechazada, KM ya terminó de atenderla y la CPU no debe quedar reservada
                        if (!reanudar_proceso_en_misma_cpu(proceso)) {
                            log_error(logger, "No se pudo devolver el proceso %u a la CPU que realizó MEM_FREE", pid);
                        }
                    }
                }

                break;
            }

            case MSG_KM_LEER_DATOS: {
                t_buffer* buffer = buffer_recibir(fd_kernel_memory);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir la respuesta de lectura para STDOUT");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                uint32_t resultado = buffer_read_uint32(buffer);

                if (resultado == 0) {
                    log_error(logger, "Kernel Memory no pudo leer los datos para STDOUT del PID %u", pid);
                    buffer_destroy(buffer);
                    break;
                }

                uint32_t tamanio = buffer_read_uint32(buffer);
                void* contenido = malloc(tamanio);

                if (contenido == NULL && tamanio > 0) {
                    log_error(logger, "No se pudo reservar memoria para la respuesta de STDOUT");
                    buffer_destroy(buffer);
                    break;
                }

                buffer_read(buffer, contenido, tamanio);
                buffer_destroy(buffer);

                if (enviar_stdout_a_io(pid, contenido, tamanio) < 0) {
                    log_error(logger, "No se pudo enviar el contenido de STDOUT a IO para el PID %u", pid);
                }

                free(contenido);
                break;
            }

                        case MSG_KM_ESCRIBIR_DATOS: {
                t_buffer* buffer = buffer_recibir(fd_kernel_memory);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir la respuesta de escritura de STDIN");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                uint32_t resultado = buffer_read_uint32(buffer);
                buffer_destroy(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso == NULL) {
                    log_error(logger, "No se encontró el proceso %u al confirmar la escritura de STDIN", pid);
                    break;
                }

                if (resultado == 0) {
                    log_error(logger, "Kernel Memory no pudo escribir los datos de STDIN del PID %u", pid);
                    break;
                }

                bool escritura_diferida =
                    proceso->estado == SUSP_READY &&
                    proceso->contenido_stdin_pendiente != NULL;

                free(proceso->contenido_stdin_pendiente);
                proceso->contenido_stdin_pendiente = NULL;
                proceso->tamanio_stdin_pendiente = 0;

                proceso->io_pendiente = IO_PENDIENTE_NINGUNA;
                proceso->direccion_io = 0;
                proceso->tamanio_io = 0;

                if (escritura_diferida) {
                    des_suspender_a_ready(pid);
                    log_info(logger, "## (%u) finalizó IO y pasa de SUSP_READY a READY", pid);
                } else {
                    desbloquear_proceso(proceso);

                    if (proceso->estado == SUSP_READY)
                        log_info(logger, "## (%u) finalizó IO y pasa a SUSP. READY", pid);
                    else
                        log_info(logger, "## (%u) finalizó IO y pasa a READY", pid);
                }

                break;
            }
            

            case MSG_OK: {
            // No pasa naranja
                break;
            }

            // KM confirma fin de compactación
            case MSG_FIN_COMPACTACION: {
                fin_compactacion();
                break;
            }

            // KM avisa que hay memoria disponible (despertar mediano plazo)
            case MSG_MEMORIA_DISPONIBLE: {
                log_info(logger, "## KM - Memoria disponible");

                /* Primero se reintentan los MEM_ALLOC que mantienen una CPU reservada. 
                 El mediano plazo se despierta cuando esos pedidos terminan o cuando no existe ninguno pendiente */
                reintentar_mem_alloc_pendientes();

                if (!hay_mem_alloc_pendiente()) despertar_planificador_mediano();
                break;
            }

            // KM avisa corrupción
            case MSG_MEMORIA_CORRUPTA: {
                log_error(logger, "## BSOD - Memoria corrupta detectada");
                finalizar_todos_los_procesos();
                exit(EXIT_FAILURE);
                break;
            }
            case MSG_DES_SUSPENDER_PROCESO: {
                t_buffer* buffer = buffer_recibir(fd_kernel_memory);

                if (buffer == NULL) {
                    log_error(logger, "No se pudo recibir la respuesta de des-suspensión");
                    break;
                }

                uint32_t pid = buffer_read_uint32(buffer);
                uint32_t resultado = buffer_read_uint32(buffer);
                buffer_destroy(buffer);

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (proceso == NULL) {
                    log_error(logger, "No se encontró el proceso %u al confirmar la des-suspensión", pid);
                    break;
                }

                if (resultado == 0) {
                    proceso->desuspension_en_curso = false;
                    log_warning(logger, "Kernel Memory postergó la des-suspensión del PID %u", pid);
                    break;
                }

                if (proceso->io_pendiente == IO_PENDIENTE_STDIN && proceso->contenido_stdin_pendiente != NULL) {
                    int envio = solicitar_escritura_stdin_a_km(pid, proceso->direccion_io, proceso->tamanio_stdin_pendiente, proceso->contenido_stdin_pendiente);
                    if (envio < 0) {
                        log_error(logger, "No se pudo escribir el STDIN pendiente del PID %u después de des-suspenderlo", pid);
                    }

                    break;
                }

                des_suspender_a_ready(pid);
                break;
            }
            
            

            default:
                log_warning(logger, "## KM - código desconocido: %d", op);
                break;
        }
    }
    return NULL;
}