#include "conexiones_km.h"

static int fd_kernel_scheduler = -1;
static pthread_mutex_t mutex_envio_scheduler = PTHREAD_MUTEX_INITIALIZER;

static bool notificar_scheduler(t_msg_tipo codigo) {
    pthread_mutex_lock(&mutex_envio_scheduler);

    bool enviado = false;

    if (fd_kernel_scheduler != -1) {
        enviado = send(fd_kernel_scheduler, &codigo, sizeof(t_msg_tipo), MSG_NOSIGNAL) == sizeof(t_msg_tipo);
    }

    pthread_mutex_unlock(&mutex_envio_scheduler);

    if (!enviado) {
        log_warning(logger, "No se pudo notificar al Kernel Scheduler");
    }

    return enviado;
}

static void esperar_desconexion_memory_stick(int fd_stick) {
    while (true) {
        char byte;
        ssize_t resultado = recv(fd_stick, &byte, sizeof(char), MSG_PEEK | MSG_DONTWAIT);

        if (resultado == 0) break;
        if (resultado < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) break;
        usleep(200000);
    }

    if (km_desregistrar_memory_stick(fd_stick)) {
        notificar_scheduler(MSG_MEMORIA_CORRUPTA);
    }
}

static bool solicitar_desalojo_para_compactacion(int fd_kernel_scheduler) {
    t_msg_tipo pedido = MSG_INICIAR_COMPACTACION;

    pthread_mutex_lock(&mutex_envio_scheduler);
    bool enviado = send(fd_kernel_scheduler, &pedido, sizeof(t_msg_tipo), MSG_NOSIGNAL) == sizeof(t_msg_tipo);
    pthread_mutex_unlock(&mutex_envio_scheduler);

    if (!enviado) {
        log_error(logger, "No se pudo solicitar el desalojo para compactación");
        return false;
    }

    t_msg_tipo respuesta;

    if (recv(fd_kernel_scheduler,&respuesta, sizeof(t_msg_tipo), MSG_WAITALL) <= 0) {
        log_error(logger, "No se recibió confirmación de desalojo para compactación");
        return false;
    }

    if (respuesta != MSG_DESALOJO_CONFIRMADO) {
        log_error(logger, "Respuesta inesperada al solicitar compactación: %u", respuesta);
        return false;
    }

    log_info(logger,"Kernel Scheduler confirmó el desalojo de las CPUs");

    return true;
}

//Notifica al scheduler que ya terminó la compactación (para que no se quede pausado toda la vida)
static bool notificar_fin_compactacion(int fd_kernel_scheduler) {
    t_msg_tipo mensaje = MSG_FIN_COMPACTACION;

    pthread_mutex_lock(&mutex_envio_scheduler);
    bool enviado = send(fd_kernel_scheduler, &mensaje, sizeof(t_msg_tipo), MSG_NOSIGNAL) == sizeof(t_msg_tipo);
    pthread_mutex_unlock(&mutex_envio_scheduler);

    if (!enviado) {
        log_error(logger, "No se pudo notificar el fin de la compactación");
        return false;
    }

    return true;
}


void* atender_clientes_km(void* arg) {
    int fd_cliente = *(int*)arg;
    free(arg);

    t_msg_tipo tipo_mensaje;
    // Recibimos el tipo de handshake
    if (recibir_handshake(fd_cliente, &tipo_mensaje, logger) < 0) {
        close(fd_cliente);
        return NULL;
    }

    // Respondemos con nuestro código para confirmar identidad
    if (enviar_confirmacion(fd_cliente, MSG_OK, logger) < 0) {
        close(fd_cliente);
        return NULL;
    }

    switch (tipo_mensaje) {
        case MSG_HANDSHAKE_KERNEL_SCHEDULER:{
            // LOG OBLIGATORIO 
            log_info(logger, "## Kernel Scheduler Conectado - FD del socket: %d", fd_cliente);
            
            pthread_mutex_lock(&mutex_envio_scheduler);
            fd_kernel_scheduler = fd_cliente;
            pthread_mutex_unlock(&mutex_envio_scheduler);
           
            t_msg_tipo tipo;
            // ME QUEDO ESCUCHANDO AL KS
            while (recv(fd_cliente, &tipo,sizeof(t_msg_tipo), MSG_WAITALL) > 0) {
            // LE RESPONDO A KS CUANTA MEMORIA TENGO LIBRE
                if (tipo == MSG_CONSULTAR_MEMORIA_LIBRE) {
                        uint32_t memoria_libre = km_memoria_libre();
                        pthread_mutex_lock(&mutex_envio_scheduler);
                        send(fd_cliente, &memoria_libre, sizeof(uint32_t), 0);
                        pthread_mutex_unlock(&mutex_envio_scheduler);
                } else if (tipo == MSG_CREAR_PROCESO) {
                    // El KS envia mensaje en paquete: [pid (uint32) | largo_path (uint32) | path]
                    // paquete_recibir lee el tamaño del buffer y el contenido de una sola vez
                    uint32_t size;
                    recv(fd_cliente, &size, sizeof(uint32_t), MSG_WAITALL);

                    t_buffer* buffer = buffer_create(size);

                    recv(fd_cliente, buffer->stream, size, MSG_WAITALL);

                    uint32_t pid = buffer_read_uint32(buffer);
                    char* path = buffer_read_string(buffer);

                    log_info(logger, "PID RECIBIDO CREAR_PROCESO: %u", pid);
                    log_info(logger, "PATH RECIBIDO: %s", path);

                    buffer_destroy(buffer);

                    km_crear_proceso(pid, path);
                    free(path);

                    // Confirmar al Scheduler
                    t_msg_tipo ok = MSG_OK;
                    pthread_mutex_lock(&mutex_envio_scheduler);
                    send(fd_cliente, &ok, sizeof(t_msg_tipo), 0);
                    pthread_mutex_unlock(&mutex_envio_scheduler);

                } else if (tipo == MSG_EXIT) {
                    uint32_t pid;
                    
                    ssize_t bytes_recibidos = recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);

                    if (bytes_recibidos != (ssize_t)sizeof(uint32_t)) {
                        log_error(logger, "No se pudo recibir el PID del proceso a finalizar");
                        break;
                    }

                    bool proceso_finalizado = km_finalizar_proceso(pid);

                    if (!proceso_finalizado) {
                        log_error(logger, "## PID: %u - Kernel Memory no pudo finalizar el proceso", pid);
                    } else {
                        // La finalización puede liberar uno o varios segmentos
                        notificar_scheduler(MSG_MEMORIA_DISPONIBLE);
                    }

                } 
                
                else if (tipo == MSG_MEM_ALLOC) {
                    t_buffer* buffer = buffer_recibir(fd_cliente);

                    if (buffer == NULL) {
                        log_error(logger, "No se pudo recibir payload de MEM_ALLOC");
                        break;
                    }

                    uint32_t pid = buffer_read_uint32(buffer);
                    uint32_t id_segmento = buffer_read_uint32(buffer);
                    uint32_t tamanio = buffer_read_uint32(buffer);

                    t_resultado_crear_segmento resultado = km_crear_segmento(pid, id_segmento, tamanio);

                    bool ok = false;

                    switch (resultado) {
                        case KM_SEGMENTO_CREADO:
                            ok = true;
                            break;

                        case KM_SEGMENTO_REQUIERE_COMPACTACION: {
                            log_info(logger, "## PID: %u - Se requiere compactación para crear el segmento %u", pid, id_segmento);
                            
                            // Antes de compactar, el Kernel Scheduler debe desalojar todos los procesos que se encuentren ejecutando.
                            if (!solicitar_desalojo_para_compactacion(fd_cliente)) {
                                ok = false;
                                break;
                            }
                            //La compactación actualizará las tablas de segmentos cuando el movimiento físico se complete correctamente.
                            bool compactacion_correcta = km_compactar(km_mover_rango_fisico);

                            t_resultado_crear_segmento resultado_reintento = KM_SEGMENTO_ERROR;

                            if (compactacion_correcta) {
                                //Luego de compactar, se vuelve a intentar la creación del segmento que originó el pedido.
                                resultado_reintento = km_crear_segmento(pid, id_segmento, tamanio);
                            }
                            
                            bool fin_notificado = notificar_fin_compactacion(fd_cliente);

                            ok = compactacion_correcta && fin_notificado && resultado_reintento == KM_SEGMENTO_CREADO;

                            if (!ok) {
                                log_warning(logger, "## PID: %u - No se pudo completar la creación del segmento %u luego de compactar", pid, id_segmento);
                            }

                            break;
                            }

                        case KM_SEGMENTO_SIN_ESPACIO:
                            log_warning(logger, "## PID: %u - No hay espacio suficiente para crear el segmento %u", pid, id_segmento);

                            ok = false;
                            break;

                        case KM_SEGMENTO_ERROR:
                        default:
                            // El pedido era inválido o ocurrió un error inesperado.
                            log_error(logger, "## PID: %u - Error al crear el segmento %u", pid, id_segmento);

                            ok = false;
                            break;
                    }
                    buffer_destroy(buffer);

                    t_paquete* respuesta = paquete_create(MSG_MEM_ALLOC);

                    buffer_add_uint32(respuesta->buffer, pid);
                    buffer_add_uint32(respuesta->buffer, ok ? 1 : 0);

                    pthread_mutex_lock(&mutex_envio_scheduler);
                    paquete_enviar(respuesta, fd_cliente);
                    pthread_mutex_unlock(&mutex_envio_scheduler);

                    paquete_destroy(respuesta);

                } else if (tipo == MSG_MEM_FREE) {
                    t_buffer* buffer = buffer_recibir(fd_cliente);

                    if (buffer == NULL) {
                        log_error(logger, "No se pudo recibir payload de MEM_FREE");
                        break;
                    }

                    uint32_t pid = buffer_read_uint32(buffer);
                    uint32_t id_segmento = buffer_read_uint32(buffer);

                    bool ok = km_eliminar_segmento(pid, id_segmento);

                    buffer_destroy(buffer);

                    t_paquete* respuesta = paquete_create(MSG_MEM_FREE);

                    buffer_add_uint32(respuesta->buffer, pid);
                    buffer_add_uint32(respuesta->buffer, ok ? 1 : 0);

                    pthread_mutex_lock(&mutex_envio_scheduler);
                    paquete_enviar(respuesta, fd_cliente);
                    pthread_mutex_unlock(&mutex_envio_scheduler);

                    paquete_destroy(respuesta);
                    if (ok) {
                        notificar_scheduler(MSG_MEMORIA_DISPONIBLE);// Se liberó memoria principal, por lo que puede des-suspenderse otro proceso
                    }

                } else if (tipo == MSG_KM_LEER_DATOS) {
                    t_buffer* buffer = buffer_recibir(fd_cliente);

                    if (buffer == NULL) {
                        log_error(logger, "No se pudo recibir la solicitud de lectura para STDOUT");
                        continue;
                    }

                    uint32_t pid = buffer_read_uint32(buffer);
                    uint32_t direccion = buffer_read_uint32(buffer);
                    uint32_t tamanio = buffer_read_uint32(buffer);

                    buffer_destroy(buffer);

                    void* contenido = malloc(tamanio);

                    if (contenido == NULL && tamanio > 0) {
                        log_error(logger, "No se pudo reservar memoria para la lectura de STDOUT");
                        continue;
                    }

                    /*
                    * Esta función todavía debe conectarse con la implementación
                    * real de lectura de Memory Stick.
                    */
                    bool lectura_correcta = km_leer_datos(pid, direccion, tamanio, contenido);

                    t_paquete* respuesta = paquete_create(MSG_KM_LEER_DATOS);

                    buffer_add_uint32(respuesta->buffer, pid);
                    buffer_add_uint32(respuesta->buffer, lectura_correcta ? 1 : 0);

                    if (lectura_correcta) {
                        buffer_add_uint32(respuesta->buffer, tamanio);
                        buffer_add(respuesta->buffer, contenido, tamanio);
                    }

                    pthread_mutex_lock(&mutex_envio_scheduler);
                    paquete_enviar(respuesta, fd_cliente);
                    pthread_mutex_unlock(&mutex_envio_scheduler);

                    paquete_destroy(respuesta);
                    free(contenido);
                } else if (tipo == MSG_KM_ESCRIBIR_DATOS) {
                    t_buffer* buffer = buffer_recibir(fd_cliente);

                    if (buffer == NULL) {
                        log_error(logger, "No se pudo recibir la solicitud de escritura de STDIN");
                        continue;
                    }

                    uint32_t pid = buffer_read_uint32(buffer);
                    uint32_t direccion = buffer_read_uint32(buffer);
                    uint32_t tamanio = buffer_read_uint32(buffer);

                    void* contenido = NULL;

                    if (tamanio > 0) {
                        contenido = malloc(tamanio);

                        if (contenido == NULL) {
                            log_error(logger, "No se pudo reservar memoria para escribir STDIN");
                            buffer_destroy(buffer);
                            continue;
                        }

                        buffer_read(buffer, contenido, tamanio);
                    }

                    buffer_destroy(buffer);
                    
                    bool escritura_correcta = km_escribir_datos(pid, direccion, tamanio, contenido);//Realiza la escritura en Momory Sticks

                    free(contenido);

                    t_paquete* respuesta = paquete_create(MSG_KM_ESCRIBIR_DATOS);

                    buffer_add_uint32(respuesta->buffer, pid);
                    buffer_add_uint32(respuesta->buffer, escritura_correcta ? 1 : 0);

                    pthread_mutex_lock(&mutex_envio_scheduler);
                    paquete_enviar(respuesta, fd_cliente);
                    pthread_mutex_unlock(&mutex_envio_scheduler);

                    paquete_destroy(respuesta);
                } else if (tipo == MSG_SUSPENDER_PROCESO) {
                    uint32_t pid;
                    recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                    log_warning(logger, "[SCHEDULER] Solicitud de suspensión recibida - PID: %u", pid);

                    bool ok = km_suspender_proceso(pid);
                    log_warning(logger, "[SCHEDULER] Respondiendo suspensión - PID: %u - Resultado: %s", pid, ok ? "OK" : "ERROR");

                    // Notificar al KS que terminó la suspensión
                    t_msg_tipo respuesta = ok ? MSG_OK : MSG_RECHAZADO;
                    pthread_mutex_lock(&mutex_envio_scheduler);
                    send(fd_cliente, &respuesta, sizeof(t_msg_tipo), 0);
                    pthread_mutex_unlock(&mutex_envio_scheduler);

                    if (ok) {
                        // Avisar que hay más memoria disponible para des-suspender otros
                        notificar_scheduler(MSG_MEMORIA_DISPONIBLE);
                    }

                } else if (tipo == MSG_DES_SUSPENDER_PROCESO) {
                    uint32_t pid;
                    if (recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL) != sizeof(uint32_t)) {
                        log_error(logger, "Error al recibir PID para des-suspender");
                        continue;
                    }

                    bool ok = km_des_suspender_proceso(pid);

                    t_paquete* respuesta = paquete_create(MSG_DES_SUSPENDER_PROCESO);
                    
                    buffer_add_uint32(respuesta->buffer, pid);
                    buffer_add_uint32(respuesta->buffer, ok ? 1 : 0);
                    
                    pthread_mutex_lock(&mutex_envio_scheduler);
                    paquete_enviar(respuesta, fd_cliente);
                    pthread_mutex_unlock(&mutex_envio_scheduler);

                    paquete_destroy(respuesta);
                    }
            }
            pthread_mutex_lock(&mutex_envio_scheduler);

            if (fd_kernel_scheduler == fd_cliente) {
                fd_kernel_scheduler = -1;
            }
            pthread_mutex_unlock(&mutex_envio_scheduler);

            close(fd_cliente);
            break;
        }  
        
        case MSG_HANDSHAKE_CPU:{
            // LOG OBLIGATORIO
            //AGREGO ID de CPU AL LOGGER- ID_CPU y FD no son lo mismo
            uint32_t id_cpu;
            if (recv(fd_cliente, &id_cpu, sizeof(uint32_t), MSG_WAITALL) <= 0) {
                log_error(logger, "Error recibiendo ID de CPU - FD: %d", fd_cliente);
                close(fd_cliente);
                return NULL;
            }

            log_info(logger, "## CPU %d Conectada - FD: %d",id_cpu, fd_cliente);

            while (1){
                t_paquete* paquete = paquete_recibir(fd_cliente);
    
                if (paquete == NULL) {
                    log_warning(logger, "CPU desconectada - FD: %d", fd_cliente);
                    break;
                }
                
                t_msg_tipo tipo = paquete->codigo_operacion;

                 if (tipo == MSG_FETCH_INSTRUCCION) {
                     // La CPU envia en paquete: [pid (uint32) | pc (uint32)]
                    
                    uint32_t pid = buffer_read_uint32(paquete->buffer);
                    uint32_t pc  = buffer_read_uint32(paquete->buffer);
                    paquete_destroy(paquete);

                    // Esperar INSTRUCTION_DELAY
                    int delay = config_get_int_value(config, "INSTRUCTION_DELAY");
                    usleep(delay * 1000);

                    // Buscar y enviar instrucción
                    char* instruccion = km_get_instruccion(pid, pc);
                    if (instruccion) {
                        uint32_t largo = strlen(instruccion) + 1;
                        send(fd_cliente, &largo, sizeof(uint32_t), 0);
                        send(fd_cliente, instruccion, largo, 0);
                    }else {
                        // Si no hay instrucción mandamos largo 0 para que la CPU lo maneje
                        uint32_t largo = 0;
                        send(fd_cliente, &largo, sizeof(uint32_t), 0); 
                    }

                } else if (tipo == MSG_SOLICITAR_CONTEXTO) {

                    uint32_t pid = buffer_read_uint32(paquete->buffer); // La CPU envía el PID del proceso cuyo contexto necesita

                    paquete_destroy(paquete);

                    t_registros_cpu registros;
                    t_list* tabla_segmentos = NULL;

                    bool contexto_encontrado = km_obtener_contexto(pid, &registros, &tabla_segmentos);

                    if (!contexto_encontrado) {
                        t_paquete* respuesta = paquete_create(MSG_RECHAZADO); // Se informa a la CPU que el PID solicitado no existe.

                        buffer_add_uint32(respuesta->buffer, pid);

                        paquete_enviar(respuesta, fd_cliente);
                        paquete_destroy(respuesta);

                        continue;
                    }
                    
                    t_paquete* respuesta = paquete_create(MSG_OK); // Se utiliza MSG_OK para indicar que el contexto fue encontrado.

                    buffer_add_uint32(respuesta->buffer, pid);

                    // Se serializan los registros individualmente
                    buffer_add_uint32(respuesta->buffer, registros.REG_PC);

                    buffer_add_uint8(respuesta->buffer, registros.REG_AX);
                    buffer_add_uint8(respuesta->buffer, registros.REG_BX);
                    buffer_add_uint8(respuesta->buffer, registros.REG_CX);
                    buffer_add_uint8(respuesta->buffer, registros.REG_DX);

                    buffer_add_uint32(respuesta->buffer, registros.REG_EAX);
                    buffer_add_uint32(respuesta->buffer, registros.REG_EBX);
                    buffer_add_uint32(respuesta->buffer, registros.REG_ECX);
                    buffer_add_uint32(respuesta->buffer, registros.REG_EDX);

                    buffer_add_uint32(respuesta->buffer, registros.REG_SI);
                    buffer_add_uint32(respuesta->buffer, registros.REG_DI);

                    uint32_t cantidad_segmentos =(uint32_t) list_size(tabla_segmentos);

                    buffer_add_uint32(respuesta->buffer, cantidad_segmentos);

                    // Cada segmento se serializa como ID, base y límite.
                    for (int i = 0; i < list_size(tabla_segmentos); i++) {

                        t_segmento* segmento = list_get(tabla_segmentos, i);

                        buffer_add_uint32(respuesta->buffer, segmento->id);
                        buffer_add_uint32(respuesta->buffer, segmento->base);
                        buffer_add_uint32(respuesta->buffer, segmento->limite);
                    }

                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);

                    // km_obtener_contexto() creó una copia de la tabla,
                    // por lo que este handler debe liberarla después de enviarla.
                    list_destroy_and_destroy_elements(tabla_segmentos, free);

                    log_info(logger, "## PID: %u - Contexto enviado a CPU %u - Segmentos: %u", pid, id_cpu, cantidad_segmentos);

                } else if (tipo == MSG_ACTUALIZAR_CONTEXTO) {
                    /*
                        El paquete debe contener:

                        PID
                        PC
                        AX, BX, CX y DX
                        EAX, EBX, ECX y EDX
                        SI y DI
                    */
                    const uint32_t bytes_esperados = sizeof(uint32_t) + sizeof(uint32_t) + 4 * sizeof(uint8_t) + 6 * sizeof(uint32_t);

                    if (paquete->buffer == NULL || paquete->buffer->size < bytes_esperados) {
                        log_error(logger,"No se pudo actualizar el contexto: paquete incompleto");

                        paquete_destroy(paquete);

                        t_msg_tipo respuesta = MSG_RECHAZADO;

                        send(fd_cliente, &respuesta, sizeof(t_msg_tipo), 0);
                        continue;
                    }

                    uint32_t pid = buffer_read_uint32(paquete->buffer);

                    t_registros_cpu registros = {0};

                    // Los registros se leen en el mismo orden utilizado por la CPU.
                    registros.REG_PC =buffer_read_uint32(paquete->buffer);
                    registros.REG_AX = buffer_read_uint8(paquete->buffer);
                    registros.REG_BX =buffer_read_uint8(paquete->buffer);
                    registros.REG_CX = buffer_read_uint8(paquete->buffer);
                    registros.REG_DX = buffer_read_uint8(paquete->buffer);
                    registros.REG_EAX = buffer_read_uint32(paquete->buffer);
                    registros.REG_EBX = buffer_read_uint32(paquete->buffer);
                    registros.REG_ECX = buffer_read_uint32(paquete->buffer);
                    registros.REG_EDX = buffer_read_uint32(paquete->buffer);
                    registros.REG_SI = buffer_read_uint32(paquete->buffer);
                    registros.REG_DI = buffer_read_uint32(paquete->buffer);

                    paquete_destroy(paquete);

                    bool actualizado = km_actualizar_registros(pid, &registros);

                    t_msg_tipo respuesta = actualizado ? MSG_OK : MSG_RECHAZADO;

                    send(fd_cliente, &respuesta, sizeof(t_msg_tipo), 0);

                    if (actualizado)
                        log_info(logger, "## PID: %u - Contexto actualizado - PC: %u - EAX: %u", pid, registros.REG_PC, registros.REG_EAX);

                }
                
                //agrego para probar syscalls
                else if (tipo == MSG_MOV_OUT) {
                    uint32_t pid = buffer_read_uint32(paquete->buffer);
                    uint32_t direccion = buffer_read_uint32(paquete->buffer);
                    uint32_t tamanio = buffer_read_uint32(paquete->buffer);
                    uint32_t valor = buffer_read_uint32(paquete->buffer);

                    paquete_destroy(paquete);

                    bool escritura_correcta = km_escribir_fisica(direccion, tamanio, &valor);

                    t_paquete* respuesta = paquete_create(escritura_correcta ? MSG_OK : MSG_RECHAZADO);

                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);

                    if (escritura_correcta)
                        log_info(logger, "## PID: %u - Escritura - Dir. Física: %u - Tamaño: %u", pid, direccion, tamanio);
                }
                else if (tipo == MSG_MOV_IN) {
                    uint32_t pid = buffer_read_uint32(paquete->buffer);
                    uint32_t direccion = buffer_read_uint32(paquete->buffer);
                    uint32_t tamanio = buffer_read_uint32(paquete->buffer);

                    paquete_destroy(paquete);

                    uint32_t valor = 0;

                    bool lectura_correcta = km_leer_fisica(direccion, tamanio, &valor);

                    t_paquete* respuesta = paquete_create(lectura_correcta ? MSG_OK : MSG_RECHAZADO);

                    if (lectura_correcta) buffer_add_uint32(respuesta->buffer, valor);

                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);

                    if (lectura_correcta)
                        log_info(logger, "## PID: %u - Lectura - Dir. Física: %u - Tamaño: %u", pid, direccion, tamanio);
                    
                }

                else if (tipo == MSG_COPY_MEM) {
                    uint32_t pid = buffer_read_uint32(paquete->buffer);
                    uint32_t origen = buffer_read_uint32(paquete->buffer);
                    uint32_t destino = buffer_read_uint32(paquete->buffer);
                    uint32_t tamanio = buffer_read_uint32(paquete->buffer);

                    paquete_destroy(paquete);

                    bool copia_correcta = km_mover_rango_fisico(origen, destino, tamanio);

                    t_paquete* respuesta = paquete_create(copia_correcta ? MSG_OK : MSG_RECHAZADO);

                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);

                    if (copia_correcta) 
                        log_info(logger, "## PID: %u - COPY_MEM - Origen: %u - Destino: %u - Tamaño: %u", pid, origen, destino, tamanio);
                    
                }

                else if(tipo == MSG_SEG_FAULT) {

                    uint32_t pid = buffer_read_uint32(paquete->buffer);

                    log_error(logger,"SEG_FAULT recibido para PID %u",pid);

                    paquete_destroy(paquete);
                }
                
                else if (tipo == MSG_SOLICITAR_TAMANIO_MAX_SEGMENTO) {
                    paquete_destroy(paquete);

                    int valor_configurado = config_get_int_value(config, "SEGMENT_MAX_SIZE");

                    if (valor_configurado <= 0) {
                        log_error(logger, "SEGMENT_MAX_SIZE contiene un valor inválido");

                        t_paquete* rechazo = paquete_create(MSG_RECHAZADO);
                        paquete_enviar(rechazo, fd_cliente);
                        paquete_destroy(rechazo);

                        continue;
                    }
                    uint32_t tamanio = (uint32_t) valor_configurado;
                    t_paquete* respuesta = paquete_create(MSG_TAMANIO_MAX_SEGMENTO);

                    buffer_add_uint32(respuesta->buffer, tamanio);

                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);

                    log_info(logger, "## SEGMENT_MAX_SIZE enviado a CPU %u: %u bytes", id_cpu, tamanio);
                }

                else if (tipo == MSG_SOLICITAR_LISTA_STICKS) {

                    paquete_destroy(paquete);

                    t_paquete* respuesta = paquete_create(MSG_LISTA_STICKS);

                    pthread_mutex_lock(&mutex_memory_sticks);

                    uint32_t cantidad_sticks = (uint32_t) list_size(lista_memory_sticks);
                    buffer_add_uint32(respuesta->buffer, cantidad_sticks);

                    for (int i = 0; i < list_size(lista_memory_sticks); i++) {
                        t_memory_stick* stick = list_get(lista_memory_sticks, i);
                        buffer_add_string(respuesta->buffer, stick->puerto);
                        buffer_add_uint32(respuesta->buffer, stick->base_global);
                        buffer_add_uint32(respuesta->buffer, stick->tamanio);
                    }

                    pthread_mutex_unlock(&mutex_memory_sticks);

                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);

                    log_info(logger, "## Lista de Memory Sticks enviada a CPU %u - Cantidad: %u", id_cpu, cantidad_sticks);
                }

            }

            break;
        }

        case MSG_HANDSHAKE_MEMORY_STICK: {
            

            t_paquete* paquete = paquete_recibir(fd_cliente);

            if(paquete == NULL){
                log_error(logger, "No se pudo recibir informacion de Memory Stick");
                close(fd_cliente);
                return NULL;
            }

            uint32_t tam_memoria = buffer_read_uint32(paquete->buffer);
            char* puerto_stick = buffer_read_string(paquete->buffer);
            
            // El Memory Stick informará su tamaño al conectarse 
            log_info(logger, "## Memory Stick de %u bytes Conectada", tam_memoria);
            log_info(logger, "##FD: %u - PUERTO: %s", fd_cliente, puerto_stick);

            bool registrado = km_registrar_memory_stick(fd_cliente, tam_memoria, puerto_stick);

            free(puerto_stick);
            paquete_destroy(paquete);

            if (!registrado) {
                close(fd_cliente);
                return NULL;
            }

            notificar_scheduler(MSG_MEMORIA_DISPONIBLE);//Se informa al Scheduler que se agregó memoria
            esperar_desconexion_memory_stick(fd_cliente); // Este hilo queda esperando una posible desconexión


            break;
        }
        
        case MSG_HANDSHAKE_SWAP: {
            uint32_t swap_block_size; //tamaño del bloque
            uint32_t swap_file_size; //tamaño del swap file

            if (recv(fd_cliente, &swap_block_size, sizeof(uint32_t), MSG_WAITALL) <= 0 ||
                recv(fd_cliente, &swap_file_size, sizeof(uint32_t), MSG_WAITALL) <= 0) {
                log_error(logger, "No se pudo recibir la metadata de SWAP");
                close(fd_cliente);
                return NULL;
            }

            log_info(logger, "## SWAP Conectado - Bloque: %u bytes - Total: %u bytes",
                    swap_block_size, swap_file_size);
            
            // Guardar el fd y registrar el SWAP para poder usarlo después
            km_registrar_swap(fd_cliente, swap_block_size, swap_file_size);

            // Mantener la conexión abierta — el hilo queda vivo
            // (el SWAP no manda mensajes proactivos, solo responde pedidos del KM)
            char dummy;
            while (recv(fd_cliente, &dummy, 1, MSG_PEEK | MSG_DONTWAIT) != 0) {
                usleep(500000);
            }
            log_warning(logger, "## SWAP desconectado");
            break;
        }

        default:
            log_warning(logger, "Conexión desconocida recibida en FD: %d", fd_cliente);
            close(fd_cliente);
            return NULL;
    }

    // Por ahora para el Check 1, mantenemos la conexión para que el Scheduler no de error
    return NULL;
}