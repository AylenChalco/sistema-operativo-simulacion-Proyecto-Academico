#include "io_ks.h"
#include "planificador.h"

static int enviar_todo(int fd, void* datos, size_t tamanio) { //Envía todo en una sola llamada
    size_t enviados = 0;
    char* buffer = datos;

    while (enviados < tamanio) {
        ssize_t bytes = send(fd, buffer + enviados, tamanio - enviados, 0);

        if (bytes <= 0) {
            return -1;
        }

        enviados += bytes;
    }

    return 0;
}

static int recibir_todo(int fd, void* destino, size_t tamanio) { //Recibe todo en una sola llamada
    size_t recibidos = 0;
    char* buffer = destino;

    while (recibidos < tamanio) {
        ssize_t bytes = recv(fd, buffer + recibidos, tamanio - recibidos, MSG_WAITALL);

        if (bytes <= 0) {
            return -1;
        }

        recibidos += bytes;
    }

    return 0;
}

static int enviar_uint32(int fd, uint32_t valor) {
    return enviar_todo(fd, &valor, sizeof(uint32_t));
}

static int recibir_uint32(int fd, uint32_t* valor) {
    return recibir_todo(fd, valor, sizeof(uint32_t));
}

static int enviar_codigo(int fd, t_msg_tipo codigo) {
    return enviar_todo(fd, &codigo, sizeof(t_msg_tipo));
}

static int obtener_fd_io(t_io_tipo tipo_buscado) {
    int fd_encontrado = -1;

    pthread_mutex_lock(&mutex_ios);

    for (int i = 0; i < list_size(ios_conectadas); i++) {
        t_io_conectada* io = list_get(ios_conectadas, i);

        if (io->tipo == tipo_buscado) {
            fd_encontrado = io->fd;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_ios);

    return fd_encontrado;
}


int enviar_sleep_a_io(uint32_t pid, uint32_t tiempo_ms) {
    int fd_io = obtener_fd_io(IO_SLEEP);

    if (fd_io < 0) {
        log_error(logger, "No hay IO de tipo SLEEP conectada");
        return -1;
    }

    if (enviar_codigo(fd_io, MSG_IO_SLEEP) < 0 ||
        enviar_uint32(fd_io, pid) < 0 ||
        enviar_uint32(fd_io, tiempo_ms) < 0) {
        log_error(logger, "No se pudo enviar la peticion SLEEP a IO");
        return -1;
    }

    return 0; 
}

int enviar_stdout_a_io(uint32_t pid, const void* contenido, uint32_t tamanio) {
    int fd_io = obtener_fd_io(IO_STDOUT);

    if (fd_io < 0) {
        log_error(logger, "No hay IO de tipo STDOUT conectada");
        return -1;
    }

    if (contenido == NULL && tamanio > 0) {
        log_error(logger, "Contenido inválido para STDOUT");
        return -1;
    }

    if (enviar_codigo(fd_io, MSG_IO_STDOUT) < 0 ||
        enviar_uint32(fd_io, pid) < 0 ||
        enviar_uint32(fd_io, tamanio) < 0 ||
        enviar_todo(fd_io, (void*) contenido, tamanio) < 0) {

        log_error(logger, "No se pudo enviar la petición STDOUT a IO");

        return -1;
    }

    return 0;
}

int solicitar_lectura_stdout_a_km(uint32_t pid, uint32_t direccion, uint32_t tamanio) {
    t_paquete* paquete = paquete_create(MSG_KM_LEER_DATOS);

    if (paquete == NULL) {
        log_error(logger, "No se pudo crear el paquete de lectura para STDOUT");
        return -1;
    }

    buffer_add_uint32(paquete->buffer, pid);
    buffer_add_uint32(paquete->buffer, direccion);
    buffer_add_uint32(paquete->buffer, tamanio);

    paquete_enviar(paquete, fd_kernel_memory);
    paquete_destroy(paquete);

    return 0;
}

int enviar_stdin_a_io(uint32_t pid, uint32_t dir_logica, uint32_t tamano) {
    (void) dir_logica;

    int fd_io = obtener_fd_io(IO_STDIN);

    if (fd_io < 0) {
        log_error(logger, "No hay IO de tipo STDIN conectada");
        return -1;
    }

    if (enviar_codigo(fd_io, MSG_IO_STDIN) < 0 ||
        enviar_uint32(fd_io, pid) < 0 ||
        enviar_uint32(fd_io, tamano) < 0) {
        log_error(logger, "No se pudo enviar la peticion STDIN a IO");
        return -1;
    }

    return 0;
}

int solicitar_escritura_stdin_a_km(uint32_t pid, uint32_t direccion, uint32_t tamanio, const void* contenido) {
    if (contenido == NULL && tamanio > 0) {
        log_error(logger, "Contenido inválido para la escritura de STDIN");
        return -1;
    }

    t_paquete* paquete = paquete_create(MSG_KM_ESCRIBIR_DATOS);

    if (paquete == NULL) {
        log_error(logger, "No se pudo crear el paquete de escritura de STDIN");
        return -1;
    }

    buffer_add_uint32(paquete->buffer, pid);
    buffer_add_uint32(paquete->buffer, direccion);
    buffer_add_uint32(paquete->buffer, tamanio);

    if (tamanio > 0) {
        buffer_add(paquete->buffer, (void*) contenido, tamanio);
    }

    paquete_enviar(paquete, fd_kernel_memory);
    paquete_destroy(paquete);

    return 0;
}

static void remover_io(int fd) {
    pthread_mutex_lock(&mutex_ios);
    
    bool _es(void* elem) {
        return ((t_io_conectada*) elem)->fd == fd;
    }
    
    t_io_conectada* io = list_remove_by_condition(ios_conectadas, _es);
    if (io != NULL) {
        free(io);
    }
    
    pthread_mutex_unlock(&mutex_ios);
}

void atender_io(int fd_cliente, t_io_tipo tipo) {
    while (1) {
        t_msg_codigo op;
        int bytes = recv(fd_cliente, &op, sizeof(t_msg_codigo), MSG_WAITALL);
        if (bytes <= 0) {
            log_info(logger, "## IO desconectada - FD: %d", fd_cliente);
            remover_io(fd_cliente);
            return;
        }

        switch (op) {
            // [uint32 pid]
            case MSG_IO_FIN: {
                uint32_t pid;

                if (recibir_uint32(fd_cliente, &pid) < 0) {
                    log_error(logger, "No se pudo recibir PID de fin de IO");
                    return;
                }

                t_proceso* proceso = buscar_proceso_por_pid(pid);

                if (tipo == IO_STDIN) {
                    uint32_t tamanio;

                    if (recibir_uint32(fd_cliente, &tamanio) < 0) {
                        log_error(logger, "No se pudo recibir tamaño de STDIN");
                        return;
                    }

                    void* contenido = NULL;

                    if (tamanio > 0) {
                        contenido = malloc(tamanio);

                        if (contenido == NULL) {
                            log_error(logger, "No se pudo reservar memoria para el resultado de STDIN");
                            return;
                        }

                        if (recibir_todo(fd_cliente, contenido, tamanio) < 0) {
                            log_error(logger, "No se pudo recibir el contenido de STDIN");
                            free(contenido);
                            return;
                        }
                    }

                    if (proceso == NULL) {
                        log_error(logger, "No se encontró el proceso %u al finalizar STDIN", pid);
                        free(contenido);
                        break;
                    }

                    if (proceso->io_pendiente != IO_PENDIENTE_STDIN) {
                        log_warning(logger, "El proceso %u no tenía una operación STDIN pendiente", pid);
                    }

                    if (tamanio != proceso->tamanio_io) {
                        log_warning(logger, "STDIN devolvió %u bytes para el PID %u, pero se esperaban %u", tamanio, pid, proceso->tamanio_io);
                    }

                    bool proceso_bloqueado = false;
                    bool proceso_suspendido = false;

                    /* La verificación se hace usando mutex_block para coordinarse con el timer de suspensión. 
                     Si continúa en BLOCK, se invalida el timer porque la IO ya terminó y solo falta escribir en memoria.*/
                    pthread_mutex_lock(&mutex_block);

                    if (proceso->estado == BLOCK) {
                        proceso->generacion_bloqueo++;
                        proceso_bloqueado = true;
                    } else if (proceso->estado == SUSP_BLOCK) {
                        proceso_suspendido = true;
                    }

                    pthread_mutex_unlock(&mutex_block);

                    if (proceso_suspendido) {
                        free(proceso->contenido_stdin_pendiente);
                        proceso->contenido_stdin_pendiente = contenido;
                        proceso->tamanio_stdin_pendiente = tamanio;

                        desbloquear_proceso(proceso);

                        log_info(logger, "## (%u) finalizó STDIN y pasa a SUSP. READY con la escritura pendiente", pid);
                        break;
                    }

                    if (!proceso_bloqueado) {
                        log_warning(logger, "El PID %u terminó STDIN en un estado inesperado: %s",
                                    pid, estado_to_string(proceso->estado));
                        free(contenido);
                        break;
                    }

                    int resultado = solicitar_escritura_stdin_a_km(pid, proceso->direccion_io, tamanio, contenido);

                    free(contenido);

                    if (resultado < 0) {
                        log_error(logger, "No se pudo solicitar a Kernel Memory la escritura de STDIN para el PID %u", pid);
                    }
                    
                    // El proceso continúa en BLOCK, se va a desbloquear cuando Kernel Memory confirme la escritura.
                    break;
                }
                // Para SLEEP y STDOUT, la operación termina cuando la IO envía MSG_IO_FIN.
                if (proceso != NULL) {
                    desbloquear_proceso(proceso);
                    if (proceso->estado == SUSP_READY)
                        log_info(logger, "## (%d) finalizó IO y pasa a SUSP. READY", proceso->pid);
                    else
                        log_info(logger, "## (%d) finalizó IO y pasa a READY", proceso->pid);
                }

                break;
            }

            default:
                log_warning(logger, "## IO FD %d - código desconocido: %d", fd_cliente, op);
                break;
        }
    }
}

void io_agregar(int fd, t_io_tipo tipo) {
    t_io_conectada* io = malloc(sizeof(t_io_conectada));
    io->fd   = fd;
    io->tipo = tipo;

    pthread_mutex_lock(&mutex_ios);
    list_add(ios_conectadas, io);
    pthread_mutex_unlock(&mutex_ios);
}