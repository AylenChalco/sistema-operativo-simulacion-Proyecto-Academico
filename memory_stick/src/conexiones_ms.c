#include "conexiones_ms.h"
#include "memory_stick.h"
#include <unistd.h>      // close
#include <stdlib.h>      // free
#include <sys/socket.h>  // recv


void* atender_cpu(void* fd_ptr){

    int fd = *(int*)fd_ptr;
    free(fd_ptr);

    // HANDSHAKE INICIAL
    t_msg_tipo tipo;
    int bytes = recv(fd, &tipo, sizeof(t_msg_tipo), 0);

    if(bytes <= 0){
        log_error(logger, "Error en handshake");
        close(fd);
        return NULL;
    }

    switch (tipo) {

        case MSG_HANDSHAKE_CPU:
            log_info(logger, "## CPU conectada - FD: %d", fd);
        
        //// Respondemos con nuestro código para confirmar identidad
        t_msg_tipo respuesta = MSG_HANDSHAKE_MEMORY_STICK;

        if (send(fd, &respuesta, sizeof(t_msg_tipo), 0) <= 0) {
            log_error(logger, "Error enviando handshake a CPU - FD: %d", fd);
            close(fd);
            return NULL;
        }

            break;

        default:
            log_error(logger, "Conexion invalida - FD: %d", fd);
            close(fd);
            return NULL;
    }

    // LOOP DE OPERACIONES
    while(1){

        log_info(logger, "Esperando operacion...");

        int op = recibir_operacion(fd);

        if(op == -1){
            log_error(logger, "CPU desconectada - FD: %d", fd);
            close(fd);
            return NULL;
        }

        switch(op){

            case ESCRIBIR:
                log_info(logger, "## Escritura de X bytes");
                break;

            case LEER:
                log_info(logger, "## Lectura de X bytes");
                break;

            default:
                log_error(logger, "Operacion desconocida - FD: %d", fd);
                close(fd);
                return NULL;
        }
    }
}