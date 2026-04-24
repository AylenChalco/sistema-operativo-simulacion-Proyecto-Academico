#include "conexiones_ks.h"
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include <pthread.h>
#include <utils/protocolo.h>
#include <utils/sockets.h>


extern t_log* logger;

t_list* cpus_conectadas;
t_list* ios_conectadas;
pthread_mutex_t mutex_cpus = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_ios  = PTHREAD_MUTEX_INITIALIZER;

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
            if (enviar_confirmacion(fd_cliente, MSG_OK, logger) < 0) {
                log_warning(logger, "No se pudo responder handshake a CPU - FD: %d", fd_cliente);
                close(fd_cliente);
                free(fd_guardado);
                return NULL;
            }

            pthread_mutex_lock(&mutex_cpus);
            list_add(cpus_conectadas, fd_guardado);
            pthread_mutex_unlock(&mutex_cpus);
            log_info(logger, "## CPU Conectada - FD: %d", fd_cliente);
            break;
        }
        case MSG_HANDSHAKE_IO: {
            t_msg_tipo respuesta = MSG_OK;

            if (enviar_confirmacion(fd_cliente, MSG_OK, logger) < 0) {
                log_warning(logger, "No se pudo responder handshake a IO - FD: %d", fd_cliente);
                close(fd_cliente);
                free(fd_guardado);
                return NULL;
            }
        }
            pthread_mutex_lock(&mutex_ios);
            list_add(ios_conectadas, fd_guardado);
            pthread_mutex_unlock(&mutex_ios);
            log_info(logger, "## IO Conectada - FD: %d", fd_cliente);
            break;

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