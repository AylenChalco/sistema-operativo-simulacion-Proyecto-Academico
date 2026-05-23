#include "peticiones_io.h"

static int recibir_uint32(uint32_t* valor) {
    return recv(fd_kernel_scheduler, valor, sizeof(uint32_t), MSG_WAITALL) > 0 ? 0 : -1;
}

static int enviar_todo(int fd, void* datos, size_t tamanio) {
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

static int enviar_uint32(uint32_t valor) {
    return enviar_todo(fd_kernel_scheduler, &valor, sizeof(uint32_t));
}

static int enviar_fin_io(uint32_t pid) {
    t_msg_tipo mensaje = MSG_IO_FIN;

    if (enviar_todo(fd_kernel_scheduler, &mensaje, sizeof(t_msg_tipo)) < 0 ||
        enviar_uint32(pid) < 0) {
        log_error(logger, "No se pudo enviar fin de IO al Kernel Scheduler");
        return -1;
    }

    return 0;
}

static int enviar_fin_stdin(uint32_t pid, uint32_t cantidad, char* contenido) {
    t_msg_tipo mensaje = MSG_IO_FIN;

    if (enviar_todo(fd_kernel_scheduler, &mensaje, sizeof(t_msg_tipo)) < 0 ||
        enviar_uint32(pid) < 0 ||
        enviar_uint32(cantidad) < 0 ||
        enviar_todo(fd_kernel_scheduler, contenido, cantidad) < 0) {
        log_error(logger, "No se pudo enviar resultado de STDIN al Kernel Scheduler");
        return -1;
    }

    return 0;
}

static int atender_sleep(void) {
    uint32_t pid;
    uint32_t tiempo_ms;

    if (recibir_uint32(&pid) < 0 || recibir_uint32(&tiempo_ms) < 0) {
        log_error(logger, "No se pudo recibir la peticion de SLEEP");
        return -1;
    }

    if (manejar_sleep(pid, tiempo_ms) < 0) {
        return -1;
    }

    return enviar_fin_io(pid);
}

static int atender_stdin(void) {
    uint32_t pid;
    uint32_t cantidad; //Cantidad de caracteres ingresados

    if (recibir_uint32(&pid) < 0 || recibir_uint32(&cantidad) < 0) {
        log_error(logger, "No se pudo recibir la peticion de STDIN");
        return -1;
    }

    char* buffer_leido = NULL;

    if (manejar_stdin(pid, cantidad, &buffer_leido) < 0) {
        return -1;
    }

    int resultado = enviar_fin_stdin(pid, cantidad, buffer_leido);

    free(buffer_leido);

    return resultado;
}

static int atender_stdout(void) {
    uint32_t pid;
    uint32_t tamanio;

    if (recibir_uint32(&pid) < 0 || recibir_uint32(&tamanio) < 0) {
        log_error(logger, "No se pudo recibir la peticion de STDOUT");
        return -1;
    }

    char* contenido = malloc(tamanio + 1); //string a imprimir

    if (contenido == NULL) {
        log_error(logger, "No se pudo reservar memoria para STDOUT");
        return -1;
    }

    if (recv(fd_kernel_scheduler, contenido, tamanio, MSG_WAITALL) <= 0) {
        log_error(logger, "No se pudo recibir el contenido de STDOUT");
        free(contenido);
        return -1;
    }

    contenido[tamanio] = '\0';

    int resultado = manejar_stdout(pid, contenido, tamanio);

    free(contenido);

    if (resultado < 0) {
        return -1;
    }

    return enviar_fin_io(pid);
}

void esperar_peticiones(void) {
    t_msg_tipo tipo_mensaje;

    while (1) {
        ssize_t bytes_recibidos = recv(fd_kernel_scheduler, &tipo_mensaje, sizeof(t_msg_tipo), MSG_WAITALL);

        if (bytes_recibidos == 0) {
            log_warning(logger, "Kernel Scheduler cerro la conexion");
            break;
        }

        if (bytes_recibidos < 0) {
            log_error(logger, "Error recibiendo peticiones del Kernel Scheduler");
            break;
        }

        switch (tipo_mensaje) {
            case MSG_IO_SLEEP:
                if (atender_sleep() < 0) {
                    log_error(logger, "Error atendiendo SLEEP");
                    return;
                }
                break;

            case MSG_IO_STDIN:
                if (atender_stdin() < 0) {
                    log_error(logger, "Error atendiendo STDIN");
                    return;
                }
                break;

            case MSG_IO_STDOUT:
                if (atender_stdout() < 0) {
                    log_error(logger, "Error atendiendo STDOUT");
                    return;
                }
                break;

            default:
                log_warning(logger, "Mensaje desconocido desde Kernel Scheduler. Tipo: %u", tipo_mensaje);
                break;
        }
    }
}