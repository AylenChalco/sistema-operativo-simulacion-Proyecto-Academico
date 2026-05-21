#include "conexiones_km.h"
#include "instrucciones_km.h"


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
           
            t_msg_tipo tipo;
            // ME QUEDO ESCUCHANDO AL KS
            while (recv(fd_cliente, &tipo,sizeof(t_msg_tipo), MSG_WAITALL) > 0) {
            // LE RESPONDO A KS CUANTA MEMORIA TENGO LIBRE
                if (tipo == MSG_CONSULTAR_MEMORIA_LIBRE) {
                        uint32_t memoria_libre = 999999; // POR AHORA PARA EL CHECK 2 ES UN NUMERO FIJO
                        send(fd_cliente, &memoria_libre, sizeof(uint32_t), 0);
                } else if (tipo == MSG_CREAR_PROCESO) {
                    // El KS manda con paquete_enviar, que incluye un tamaño de buffer antes del payload.
                    // Hay que leer ese tamaño primero, después el contenido.
                    uint32_t buffer_size;
                    recv(fd_cliente, &buffer_size, sizeof(uint32_t), MSG_WAITALL);

                    // Recibir PID
                    uint32_t pid;
                    recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);

                    // Recibir path (largo + string)
                    uint32_t largo;
                    recv(fd_cliente, &largo, sizeof(uint32_t), MSG_WAITALL);
                    char* path = malloc(largo);
                    recv(fd_cliente, path, largo, MSG_WAITALL);

                    km_crear_proceso(pid, path);
                    free(path);

                    // Confirmar al Scheduler
                    t_msg_tipo ok = MSG_OK;
                    send(fd_cliente, &ok, sizeof(t_msg_tipo), 0);
                }
            }
          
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

            t_msg_tipo tipo;
            while (recv(fd_cliente, &tipo, sizeof(t_msg_tipo), MSG_WAITALL) > 0)
            {
                if (tipo == MSG_FETCH_INSTRUCCION) {
                    // Recibir PID y PC
                    uint32_t pid, pc;
                    // Si falla algún recv, corta el loop limpiamente
                    if(recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL) <= 0)
                        break;
                    if(recv(fd_cliente, &pc,  sizeof(uint32_t), MSG_WAITALL) <= 0)
                        break;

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
                } else if (tipo == MSG_ACTUALIZAR_CONTEXTO) {
                    uint32_t pid;
                    t_registros_cpu registros;

                    if (recv(fd_cliente, &pid, sizeof(uint32_t), MSG_WAITALL) <= 0) {
                        log_error(logger, "Error recibiendo PID para actualizar contexto");
                        break;
                    }

                    if (recv(fd_cliente, &registros, sizeof(t_registros_cpu), MSG_WAITALL) <= 0) {
                        log_error(logger, "Error recibiendo registros para actualizar contexto");
                        break;
                    }

                    log_info(logger, "## PID: %d - Contexto actualizado", pid);

                    t_msg_tipo ok = MSG_OK;
                    send(fd_cliente, &ok, sizeof(t_msg_tipo), 0);
                } else {
                    // Respondemos OK a cualquier otra cosa por ahora
                    t_msg_tipo ok = MSG_OK;
                    send(fd_cliente, &ok, sizeof(t_msg_tipo), 0);
                }   
                         
            }

            break;
        }

        case MSG_HANDSHAKE_MEMORY_STICK: {
            uint32_t tam_memoria;
            if(recv(fd_cliente, &tam_memoria, sizeof(uint32_t), MSG_WAITALL) <= 0){
                log_error(logger, "No se pudo recibir tamanio de Memory Stick");
                close(fd_cliente);
                return NULL;
            }
            // El Memory Stick informará su tamaño al conectarse 
            log_info(logger, "## Memory Stick Conectada - FD: %d - Tamanio: %u bytes", fd_cliente,tam_memoria);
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