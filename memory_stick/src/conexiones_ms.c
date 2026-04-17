#include "conexiones_ms.h"
#include "memory_stick.h"
#include <unistd.h>      // close
#include <stdlib.h>      // free
#include <sys/socket.h>  // recv


void* atender_cpu(void* arg){

    int fd_cliente = *(int*)arg;
    free(arg);

    // ------------------ HANDSHAKE INICIAL --------------
    t_msg_tipo tipo;

    // Recibimos el tipo de handshake
    int bytes = recv(fd_cliente, &tipo, sizeof(t_msg_tipo), 0);

    //validamos respuesta
    if(bytes <= 0){
        log_error(logger, "Error al recibir handshake");
        close(fd_cliente);
        return NULL;
    }

    //confirmamos que el handshake sea CPU
    switch (tipo) {
        case MSG_HANDSHAKE_CPU:
        
            // Respondemos con nuestro código para confirmar identidad
            t_msg_tipo respuesta = MSG_HANDSHAKE_MEMORY_STICK;
            send(fd_cliente, &respuesta, sizeof(t_msg_tipo), 0);

            // Validamos que nuestro codigo se ha enviado
            if (send(fd_cliente, &respuesta, sizeof(t_msg_tipo), 0) <= 0) {
                log_error(logger, "Error enviando handshake a CPU - FD: %d", fd_cliente);
                close(fd_cliente);
                return NULL;
            }
            //lOG obligatorio
            log_info(logger, "## CPU conectada - FD: %d", fd_cliente);
            break;

        default:
            log_error(logger, "Conexion invalida - FD: %d", fd_cliente);
            close(fd_cliente);
            return NULL;
    }

    // LOOP DE OPERACIONES
    while(1){

        log_info(logger, "Esperando operacion...");

        int op = recibir_operacion(fd_cliente);

        if(op == -1){
            log_error(logger, "CPU desconectada - FD: %d", fd_cliente);
            close(fd_cliente);
            log_info(logger, "Esperando operacion...");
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
                log_error(logger, "Operacion desconocida - FD: %d", fd_cliente);
                close(fd_cliente);
                return NULL;
        }
    }
}