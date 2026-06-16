#include "conexiones_km.h"


static bool solicitar_desalojo_para_compactacion(int fd_kernel_scheduler) {
    t_msg_tipo pedido = MSG_INICIAR_COMPACTACION;

    if (send(fd_kernel_scheduler, &pedido, sizeof(t_msg_tipo), 0) != sizeof(t_msg_tipo)) {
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

    if (send(fd_kernel_scheduler, &mensaje, sizeof(t_msg_tipo), 0) <= 0) {

        log_error(logger, "No se pudo notificar el fin de la compactación");

        return false;
    }

    return true;
}

//Función provicional hasta que Memory stick pueda leer y escribir
static bool mover_rango_fisico_pendiente(uint32_t direccion_origen, uint32_t direccion_destino, uint32_t tamanio) {
    log_warning(logger, "Movimiento físico pendiente - Origen: %u - Destino: %u - Tamaño: %u", direccion_origen,direccion_destino, tamanio);
    return false;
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
           
            t_msg_tipo tipo;
            // ME QUEDO ESCUCHANDO AL KS
            while (recv(fd_cliente, &tipo,sizeof(t_msg_tipo), MSG_WAITALL) > 0) {
            // LE RESPONDO A KS CUANTA MEMORIA TENGO LIBRE
                if (tipo == MSG_CONSULTAR_MEMORIA_LIBRE) {
                        uint32_t memoria_libre = km_memoria_libre();
                        send(fd_cliente, &memoria_libre, sizeof(uint32_t), 0);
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
                    send(fd_cliente, &ok, sizeof(t_msg_tipo), 0);

                } else if (tipo == MSG_MEM_ALLOC) {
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
                            bool compactacion_correcta = km_compactar(mover_rango_fisico_pendiente);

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

                    paquete_enviar(respuesta, fd_cliente);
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

                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);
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

                } else if (tipo == MSG_ACTUALIZAR_CONTEXTO) {/*
                    
                    t_registros_cpu registros;
                    
                    if (recv(fd_cliente, &registros, sizeof(t_registros_cpu), MSG_WAITALL) <= 0) {
                        log_error(logger, "Error recibiendo registros para actualizar contexto");
                        break;
                    }*/
                    uint32_t pid = buffer_read_uint32(paquete->buffer);
                    paquete_destroy(paquete);
                    //Por el momento, solo enviara un mensaje MSG_OK
                    log_info(logger, "## PID: %d - Contexto actualizado", pid);

                    t_msg_tipo ok = MSG_OK;
                    send(fd_cliente, &ok, sizeof(t_msg_tipo), 0);
                } /*else {
                    // Para MOV_IN. MOV_OUT, COPY_MEM respondemos MSG_OK de momento
                    paquete_destroy(paquete);
                    log_info(logger, "## Mensaje de lectura/escritura recibido: %d", tipo);
                    t_msg_tipo ok = MSG_OK;
                    send(fd_cliente, &ok, sizeof(t_msg_tipo), 0);
                }   */
                
                //agrego para probar syscalls
                else if(tipo == MSG_MOV_OUT) {

                    uint32_t pid = buffer_read_uint32(paquete->buffer);
                    uint32_t direccion = buffer_read_uint32(paquete->buffer);
                    uint32_t tamanio = buffer_read_uint32(paquete->buffer);
                    uint32_t valor = buffer_read_uint32(paquete->buffer);

                    log_info(logger,
                        "MOV_OUT recibido - PID:%u DIR:%u TAM:%u VALOR:%u",
                        pid,
                        direccion,
                        tamanio,
                        valor);

                    paquete_destroy(paquete);

                    t_paquete* respuesta = paquete_create(MSG_OK);
                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);
                }
                else if(tipo == MSG_MOV_IN) {

                    uint32_t pid = buffer_read_uint32(paquete->buffer);
                    uint32_t direccion = buffer_read_uint32(paquete->buffer);
                    uint32_t tamanio = buffer_read_uint32(paquete->buffer);

                    log_info(logger,
                        "MOV_IN recibido - PID:%u DIR:%u TAM:%u",
                        pid,
                        direccion,
                        tamanio);

                    paquete_destroy(paquete);

                    t_paquete* respuesta = paquete_create(MSG_OK);

                    uint32_t valor_prueba = 777;

                    buffer_add_uint32(respuesta->buffer, valor_prueba);

                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);
                }

                else if(tipo == MSG_COPY_MEM) {

                    uint32_t pid = buffer_read_uint32(paquete->buffer);
                    uint32_t origen = buffer_read_uint32(paquete->buffer);
                    uint32_t destino = buffer_read_uint32(paquete->buffer);
                    uint32_t tamanio = buffer_read_uint32(paquete->buffer);

                    log_info(logger,
                        "COPY_MEM recibido - PID:%u ORIG:%u DEST:%u TAM:%u",
                        pid,
                        origen,
                        destino,
                        tamanio);

                    paquete_destroy(paquete);

                    t_paquete* respuesta = paquete_create(MSG_OK);
                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);
                }
                else if(tipo == MSG_SEG_FAULT) {

                    uint32_t pid = buffer_read_uint32(paquete->buffer);

                    log_error(logger,
                        "SEG_FAULT recibido para PID %u",
                        pid);

                    paquete_destroy(paquete);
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
            log_info(logger, "## Memory Stick de %u bytes Conectada", tam_memoria);

            km_agregar_memoria(tam_memoria);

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