#include "conexiones_ms.h"

int conectar_kernel_memory(){

    int fd_kernel_memory = crear_conexion(ip_kernel_memory, puerto_kernel_memory);

    if(fd_kernel_memory < 0){
        log_error(logger, "No se pudo conectar a Kernel Memory en %s:%s", ip_kernel_memory,puerto_kernel_memory);
        return -1;
    }

    //handshake con Kernel Memory
    t_msg_tipo handshake = MSG_HANDSHAKE_MEMORY_STICK;
    if(enviar_handshake(fd_kernel_memory, handshake, logger, "KERNEL MEMORY") < 0){
        close(fd_kernel_memory);
        return -1;
    }
    t_msg_tipo respuesta;
    if(recibir_confirmacion(fd_kernel_memory, &respuesta, logger, "KERNEL MEMORY")<0){
        close(fd_kernel_memory);
        return -1;
    }
 
    t_paquete* paquete = paquete_create(MSG_REGISTRAR_STICK);

        buffer_add_uint32(paquete->buffer, (uint32_t)tamanio_memoria);
        buffer_add_string(paquete->buffer, puerto_escucha);
        //Agregar mas parametros

        paquete_enviar(paquete, fd_kernel_memory);
        paquete_destroy(paquete);

        log_info(logger, "## Conectado a Kernel Memory");
        return fd_kernel_memory;
    }   


static bool rango_memoria_valido(uint32_t direccion, uint32_t tamanio) { //Verifica que el rango solicitado se encuentre dentro de la memoria reservada por el MS
    uint64_t fin = (uint64_t) direccion + tamanio;
    return fin <= (uint64_t) tamanio_memoria;
}

static void responder_a_kernel(int fd_kernel, t_msg_tipo codigo) {//confirmar escrituras o informar errores a KM(mediante el código)
    t_paquete* respuesta = paquete_create(codigo);

    paquete_enviar(respuesta, fd_kernel);
    paquete_destroy(respuesta);
}

void* escuchar_kernel(void* arg) {
    int fd_kernel = *(int*) arg;
    free(arg);

    while (1) {
        t_paquete* paquete = paquete_recibir(fd_kernel);

        if (paquete == NULL) {
            log_error(logger, "Kernel Memory cerró la conexión");
            exit(EXIT_FAILURE);
        }

        switch (paquete->codigo_operacion) {
            case MSG_MS_LEER_DATOS: {
            /*  La lectura debe contener: 
                    1. Dirección local dentro del Stick
                    2. Cantidad de bytes a leer           */
                if (paquete->buffer == NULL || paquete->buffer->size < 2 * sizeof(uint32_t)) {
                    log_error(logger, "Solicitud de lectura incompleta");

                    paquete_destroy(paquete);
                    responder_a_kernel(fd_kernel, MSG_RECHAZADO);
                    break;
                }

                uint32_t direccion = buffer_read_uint32(paquete->buffer);
                uint32_t tamanio = buffer_read_uint32(paquete->buffer);

                if (!rango_memoria_valido(direccion, tamanio)) { //Se rechaza la operación si intenta acceder fuera de la memoria reservada por este stick
                    log_error(logger, "Lectura fuera de rango - Dirección: %u - Tamaño: %u", direccion, tamanio);
                    paquete_destroy(paquete);
                    responder_a_kernel(fd_kernel, MSG_RECHAZADO);
                    break;
                }

                void* contenido = NULL;

                if (tamanio > 0) {
                    contenido = malloc(tamanio);

                    if (contenido == NULL) {
                        log_error(logger, "No se pudo reservar memoria para la lectura");
                        paquete_destroy(paquete);
                        responder_a_kernel(fd_kernel, MSG_RECHAZADO);
                        break;
                    }
                    pthread_mutex_lock(&mutex_memoria);
                    memcpy(contenido, (char*) memoria + direccion, tamanio); // La dirección recibida es local a este stick, por eso se usa como offset
                    pthread_mutex_unlock(&mutex_memoria);
                }

                int delay = config_get_int_value(config, "MEMORY_DELAY");
                usleep(delay * 1000);

                t_paquete* respuesta = paquete_create(MSG_OK);

                buffer_add_uint32(respuesta->buffer, tamanio);

                if (tamanio > 0) {
                    buffer_add(respuesta->buffer, contenido, tamanio);
                }

                paquete_destroy(paquete);

                paquete_enviar(respuesta, fd_kernel);
                paquete_destroy(respuesta);

                free(contenido);

                log_info(logger, "## Lectura de %u bytes", tamanio);
                break;
            }

            case MSG_MS_ESCRIBIR_DATOS: {
                /*  Una escritura debe contener:
                        1. Dirección local dentro del Stick.
                        2. Cantidad de bytes
                        3. Contenido a escribir       */
                if (paquete->buffer == NULL || paquete->buffer->size < 2 * sizeof(uint32_t)) {
                    log_error(logger, "Solicitud de escritura incompleta");
                    paquete_destroy(paquete);
                    responder_a_kernel(fd_kernel, MSG_RECHAZADO);
                    break;
                }

                uint32_t direccion = buffer_read_uint32(paquete->buffer);
                uint32_t tamanio = buffer_read_uint32(paquete->buffer);

                uint32_t bytes_restantes =
                    paquete->buffer->size - paquete->buffer->offset;

                if (bytes_restantes < tamanio || !rango_memoria_valido(direccion, tamanio)) {
                    log_error(logger, "Escritura inválida - Dirección: %u - Tamaño: %u", direccion, tamanio);
                    paquete_destroy(paquete);
                    responder_a_kernel(fd_kernel, MSG_RECHAZADO);
                    break;
                }

                if (tamanio > 0) {
                    void* origen = (char*) paquete->buffer->stream + paquete->buffer->offset;
                    pthread_mutex_lock(&mutex_memoria);
                    memcpy((char*) memoria + direccion, origen, tamanio);
                    pthread_mutex_unlock(&mutex_memoria);
                }

                int delay = config_get_int_value(config, "MEMORY_DELAY");
                usleep(delay * 1000);

                paquete_destroy(paquete);
                responder_a_kernel(fd_kernel, MSG_OK);

                log_info(logger, "## Escritura de %u bytes", tamanio);
                break;
            }

            default:
                log_warning(logger, "Operación desconocida recibida desde Kernel Memory: %u", paquete->codigo_operacion);
                paquete_destroy(paquete);
                responder_a_kernel(fd_kernel, MSG_RECHAZADO);
                break;
        }
    }

    return NULL;
}

void iniciar_escucha_kernel(int fd_kernel){
    pthread_t hilo;

    int* fd_ptr = malloc(sizeof(int));
    *fd_ptr = fd_kernel;

    if(pthread_create(&hilo, NULL, escuchar_kernel, fd_ptr) != 0){
        log_error(logger, "Error al crear hilo de monitoreo de kernel");
        free(fd_ptr);
        return;
    }

    pthread_detach(hilo);
}

int iniciar_servidor_cpu(){
    int fd_servidor = iniciar_servidor(puerto_escucha);

    if(fd_servidor < 0){
        log_error(logger, "Error al iniciar servidor en puerto %s",puerto_escucha);
        return -1;
    }

    log_info(logger, "Servidor escuchando en puerto %s", puerto_escucha);

    return fd_servidor;
}

void esperar_cpus(int fd_servidor){
    while(1){
        int fd_cliente = aceptar_conexion(fd_servidor);

        if (fd_cliente < 0) {
        log_error(logger, "Error al aceptar conexión");
        continue;
    }
        int* fd_ptr = malloc(sizeof(int));
        *fd_ptr = fd_cliente;

        pthread_t hilo;
        if(pthread_create(&hilo, NULL, atender_cpu, fd_ptr) != 0){
            log_error(logger, "Error al crear hilo");
            close(fd_cliente);
            free(fd_ptr);

            continue;
        }
        pthread_detach(hilo);
    }
}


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

    //Recibimos el id del cpu
    uint32_t id_cpu;
    if(recv(fd_cliente, &id_cpu, sizeof(uint32_t), MSG_WAITALL) <= 0){
        log_error(logger, "Error recibiendo ID CPU");
        close(fd_cliente);
        return NULL;
    }

    // Confirmamos que el handshake sea CPU
    switch (tipo_mensaje) {
        case MSG_HANDSHAKE_CPU:
             
            //LOG OBLIGATORIO
            log_info(logger, "## CPU %u Conectada", id_cpu);
            break;

        default:
            log_error(logger, "## Conexion invalida - FD: %d", fd_cliente);
            close(fd_cliente);
            return NULL;
    }

    // LOOP DE OPERACIONES
    while(1){

        log_info(logger, "Esperando operacion...");

        t_paquete* paquete = paquete_recibir(fd_cliente);

        if(paquete == NULL){
            log_error(logger, "CPU %d desconectada - FD: %d",id_cpu, fd_cliente);
            close(fd_cliente);
            return NULL;
        }

        switch(paquete -> codigo_operacion){

            case MSG_MOV_OUT:
            {

                uint32_t pid = buffer_read_uint32(paquete->buffer);
                uint32_t direccion = buffer_read_uint32(paquete->buffer);
                uint32_t tamanio = buffer_read_uint32(paquete->buffer);
                uint32_t valor = buffer_read_uint32(paquete->buffer);

                log_info(logger,"MOV_OUT recibido - PID:%u DIR:%u TAM:%u VALOR:%u",pid,direccion,tamanio,valor);

                if(direccion + tamanio > tamanio_memoria) {
                    log_error(logger,"Acceso fuera de rango");
                    paquete_destroy(paquete);

                    t_paquete* respuesta = paquete_create(MSG_RECHAZADO);
                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);
                    break;
                }

                int delay = config_get_int_value(config,"MEMORY_DELAY"); //delay del config
                usleep(delay * 1000);

                pthread_mutex_lock(&mutex_memoria);
                memcpy((char*) memoria + direccion, &valor, tamanio);
                pthread_mutex_unlock(&mutex_memoria);
                
                log_info(logger,"## Escritura de %u bytes",tamanio);

                paquete_destroy(paquete);

                t_paquete* respuesta = paquete_create(MSG_OK);

                paquete_enviar(respuesta,fd_cliente);

                paquete_destroy(respuesta);

                break;
            }

            case MSG_MOV_IN: 
            {

                uint32_t pid = buffer_read_uint32(paquete->buffer);
                uint32_t direccion = buffer_read_uint32(paquete->buffer);
                uint32_t tamanio = buffer_read_uint32(paquete->buffer);

                log_info(logger,"MOV_IN recibido - PID:%u DIR:%u TAM:%u",pid,direccion,tamanio);

                uint32_t valor = 0;

                if(direccion + tamanio > tamanio_memoria) {
                    log_error(logger,"Acceso fuera de rango");
                    paquete_destroy(paquete);

                    t_paquete* respuesta = paquete_create(MSG_RECHAZADO);
                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);
                    break;
                }

                int delay = config_get_int_value(config,"MEMORY_DELAY"); //delay del config
                usleep(delay * 1000);

                pthread_mutex_lock(&mutex_memoria);
                memcpy(&valor, (char*) memoria + direccion, tamanio);
                pthread_mutex_unlock(&mutex_memoria);
                log_info(logger,"## Lectura de %u bytes",tamanio);

                paquete_destroy(paquete);

                t_paquete* respuesta = paquete_create(MSG_OK);

                buffer_add_uint32(respuesta->buffer,valor);

                paquete_enviar(respuesta,fd_cliente);

                paquete_destroy(respuesta);

                break;
}
            case MSG_COPY_MEM: 
            {

                uint32_t pid = buffer_read_uint32(paquete->buffer);
                uint32_t origen = buffer_read_uint32(paquete->buffer);
                uint32_t destino = buffer_read_uint32(paquete->buffer);
                uint32_t tamanio = buffer_read_uint32(paquete->buffer);

                log_info(logger,"COPY_MEM recibido - PID:%u ORIG:%u DEST:%u TAM:%u",pid,origen,destino,tamanio);

                if(origen + tamanio > tamanio_memoria || destino + tamanio > tamanio_memoria) {
                    log_error(logger,"Acceso fuera de rango");
                    paquete_destroy(paquete);

                    t_paquete* respuesta = paquete_create(MSG_RECHAZADO);
                    paquete_enviar(respuesta, fd_cliente);
                    paquete_destroy(respuesta);
                    break;
                }

                int delay = config_get_int_value(config,"MEMORY_DELAY"); //delay del config
                usleep(delay * 1000);

                pthread_mutex_lock(&mutex_memoria);
                memmove((char*)memoria + destino,(char*)memoria + origen, tamanio);
                pthread_mutex_unlock(&mutex_memoria);

                log_info(logger, "## Lectura y Escritura de %u bytes", tamanio);

                paquete_destroy(paquete);

                t_paquete* respuesta = paquete_create(MSG_OK);

                paquete_enviar(respuesta,fd_cliente);

                paquete_destroy(respuesta);

                break;
            }
            default:
                paquete_destroy(paquete);
                log_error(logger, "Operacion desconocida - FD: %d", fd_cliente);
                close(fd_cliente);
                return NULL;
        }
    }
}