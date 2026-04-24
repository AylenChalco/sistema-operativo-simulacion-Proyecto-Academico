#include "conexiones_ms.h"


void* atender_cpu(void* arg){

    int fd_cliente = *(int*)arg;
    free(arg);

    // ------------------ HANDSHAKE INICIAL --------------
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

    // Confirmamos que el handshake sea CPU
    switch (tipo_mensaje) {
        case MSG_HANDSHAKE_CPU:      
            //LOG OBLIGATORIO
            log_info(logger, "## CPU conectada - FD: %d", fd_cliente);
            break;

        default:
            log_error(logger, "## Conexion invalida - FD: %d", fd_cliente);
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