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
    
    //envio tamaño de memoria:
    uint32_t tam = (uint32_t)tamanio_memoria;
    if(send(fd_kernel_memory, &tam, sizeof(uint32_t), 0) <= 0){
        log_error(logger, "No se pudo enviar tamanio de memoria a Kernel Memory");
        close(fd_kernel_memory);
        return -1;
    }

    log_info(logger, "## Conectado a Kernel Memory");
    return fd_kernel_memory;
}

void* escuchar_kernel(void* arg){
    int fd_kernel = *(int*)arg;
    free(arg);

    t_msg_tipo tipo;

    while(1){
        ssize_t bytes = recv(fd_kernel, &tipo, sizeof(t_msg_tipo), MSG_WAITALL);

        if(bytes == 0){
            log_warning(logger, "Kernel Memory cerro la conexion");
            exit(EXIT_FAILURE); 
        }

        if(bytes < 0){
            log_error(logger, "Error en conexion con Kernel Memory");
            exit(EXIT_FAILURE);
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

int recibir_operacion(int fd){
    int op;
    int bytes = recv(fd, &op, sizeof(int), MSG_WAITALL);

    if(bytes <= 0){
        close(fd);
        return -1;
    }

    return op;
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
            log_info(logger, "## CPU %d conectada - FD: %d", id_cpu, fd_cliente);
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
            log_error(logger, "CPU %d desconectada - FD: %d",id_cpu, fd_cliente);
            close(fd_cliente);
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