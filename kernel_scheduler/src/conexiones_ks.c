#include "conexiones_ks.h"



extern t_log* logger;

t_list* cpus_conectadas;
t_list* ios_conectadas;
pthread_mutex_t mutex_cpus = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_ios  = PTHREAD_MUTEX_INITIALIZER;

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

            pthread_mutex_lock(&mutex_cpus);
            list_add(cpus_conectadas, fd_guardado);
            pthread_mutex_unlock(&mutex_cpus);

            //AGREGO ID de CPU AL LOGGER- ID_CPU y FD no son lo mismo
            uint32_t id_cpu;
            recv(fd_cliente, &id_cpu, sizeof(uint32_t), MSG_WAITALL);

            log_info(logger, "## CPU %d Conectada - FD: %d",id_cpu, fd_cliente);
            break;
        }
        case MSG_HANDSHAKE_IO: {
            t_msg_tipo respuesta = MSG_OK;

            if (enviar_confirmacion(fd_cliente, respuesta, logger) < 0) {
                log_warning(logger, "No se pudo responder handshake a IO - FD: %d", fd_cliente);
                close(fd_cliente);
                free(fd_guardado);
                return NULL;
            }

            t_io_tipo tipo_io;

            if (recv(fd_cliente, &tipo_io, sizeof(t_io_tipo), MSG_WAITALL) <= 0) {
                log_warning(logger, "No se pudo recibir el tipo de IO - FD: %d", fd_cliente);
                close(fd_cliente);
                free(fd_guardado);
                return NULL;
            }

            if (tipo_io == IO_INVALID) {
                log_warning(logger, "Tipo de IO invalido - FD: %d", fd_cliente);
                close(fd_cliente);
                free(fd_guardado);
                return NULL;
            }

            t_io_conectada* io_conectada = malloc(sizeof(t_io_conectada));
            io_conectada->fd = fd_cliente;
            io_conectada->tipo = tipo_io;

            free(fd_guardado);

            pthread_mutex_lock(&mutex_ios);
            list_add(ios_conectadas, io_conectada);
            pthread_mutex_unlock(&mutex_ios);

            log_info(logger, "## IO Conectada - FD: %d - Tipo: %s", fd_cliente, io_tipo_to_string(tipo_io));
            break;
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