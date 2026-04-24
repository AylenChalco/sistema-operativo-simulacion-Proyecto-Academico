#include "memory_stick.h"
/* ESTA 8000 el anillado*/

int main(int argc, char* argv[]) {

    /* ---------------- VALIDO LOS PARAMETROS ---------------- */

    if(argc < 3){
      fprintf(stderr, "ERROR: Faltan parametros. Terminando programa...\n");
      exit(EXIT_FAILURE);
      }

    //parametros de .bin
    config_path = argv[1];
    tamanio_memoria = atoi(argv[2]);

    /*---------------- INICIALIZO MEMORY STICK ------------*/
    inicializar_memory_stick();
    
    log_info(logger, "## Memory Stick iniciando...");
    log_info(logger, "## Tamanio de memoria: %d bytes", tamanio_memoria);

    /*----------------RESERVO MEMORIA------------*/

    memoria = malloc(tamanio_memoria);
    if(memoria == NULL){
        log_error(logger, "Error al reservar memoria");
        exit(EXIT_FAILURE);}
    log_info(logger, "Memoria reservada: %d bytes", tamanio_memoria);

/*----------- CONEXION A KERNEL MEMORY (CLIENTE) ---------------*/
    int fd_kernel_memory = crear_conexion(ip_kernel_memory, puerto_kernel_memory);

    if(fd_kernel_memory < 0){
        log_error(logger, "No se pudo conectar a Kernel Memory en %s:%s", ip_kernel_memory,puerto_kernel_memory);
        exit(EXIT_FAILURE);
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
        exit(EXIT_FAILURE);
    }

    log_info(logger, "## Conectado a Kernel Memory");

/*------------ CONEXION A CPUs (SERVIDOR) -----------------*/
 int fd_servidor = iniciar_servidor(puerto_escucha);

    if(fd_servidor < 0){
        log_error(logger, "Error al iniciar servidor en puerto %s",puerto_escucha);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Servidor escuchando en puerto %s", puerto_escucha);

/*-----------LOOP PRINCIPAL---------*/
    while(1){
        int fd_cliente = aceptar_conexion(fd_servidor);

        if (fd_cliente < 0) {
        log_error(logger, "Error al aceptar conexión");
        continue;
    }
        int* fd_ptr = malloc(sizeof(int));
        *fd_ptr = fd_cliente;

        pthread_t hilo;
        pthread_create(&hilo, NULL, atender_cpu, fd_ptr);
        pthread_detach(hilo);
    }

    liberar_memoria();
}

int recibir_operacion(int fd){
    int op;
    int bytes = recv(fd, &op, sizeof(int), 0);

    if(bytes <= 0){
        close(fd);
        return -1;
    }

    return op;
}

void liberar_memoria(){

    if(memoria) free(memoria);
    if(config) config_destroy(config);
    if(logger) log_destroy(logger);
}