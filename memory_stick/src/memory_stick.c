#include "memory_stick.h"
#include <unistd.h>

t_log*    logger;
t_config* config;
void* memoria;
int tamanio_memoria;

int main(int argc, char* argv[]) {

    /* ---------------- VALIDO LOS PARAMETROS ---------------- */

    if(argc < 3){
      fprintf(stderr, "ERROR: Faltan parametros. Terminando programa...\n");
      exit(EXIT_FAILURE);
      }

    //parametros de .bin
    char* config_path = argv[1];
    tamanio_memoria = atoi(argv[2]);

    /*----------------- CONFIG -----------------*/
    config = iniciar_config(config_path);

    //variables archivo config
    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");
    char* ip_kernel_memory = config_get_string_value(config, "IP_KERNEL_MEMORY");
    char* puerto_kernel_memory = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");
    char* puerto_escucha = config_get_string_value(config, "PUERTO_ESCUCHA");

    /* ---------------- LOGGER ---------------- */
    
    logger = log_create("memory_stick.log", "MEMORY_STICK", true,
             log_level_from_string(log_level_str));

    if (!logger) {
        fprintf(stderr, "Error al crear logger\n");
        config_destroy(config);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "## Memory Stick iniciando...");
    log_info(logger, "## Tamanio de memoria: %d bytes", tamanio_memoria);

    /*----------------RESERVO MEMORIA------------*/

    memoria = malloc(tamanio_memoria);
    if(memoria == NULL){
        log_error(logger, "Error al reservar memoria");
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Memoria reservada: %d bytes", tamanio_memoria);


/*-----------CONEXION A KERNEL MEMORY---------------*/
    int fd_kernel_memory = crear_conexion(ip_kernel_memory, puerto_kernel_memory);

    if(fd_kernel_memory < 0){
        log_error(logger, "No se pudo conectar a Kernel Memory en %s:%s", ip_kernel_memory,puerto_kernel_memory);
        exit(EXIT_FAILURE); //podia comentarse para pobar igual el servidor
    }
    
    //Enviando handshake a Kernel Memory
    t_msg_tipo handshake = MSG_HANDSHAKE_MEMORY_STICK;
    if (send(fd_kernel_memory, &handshake, sizeof(t_msg_tipo), 0) <= 0) {
        log_error(logger, "No se pudo enviar la informacion inicial a Kernel Memory");
        return -1;
    }

    //Recibiendo Handshake de Kernel Memory
    t_msg_tipo respuesta;
    if (recv(fd_kernel_memory, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL) <= 0) {
        log_error(logger, "No se pudo recibir el handshake de Kernel Memory");
        return -1;
    }

    log_info(logger, "## Conectado a Kernel Memory");


/*------------SERVIDOR PARA CPUs-----------------*/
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
        log_error(logger, "CPU desconectada - FD: %d", fd);
        close(fd);
        return -1;
    }

    return op;
}


t_config* iniciar_config(char* config_path){

    t_config* config = config_create(config_path);

    if(config == NULL){
        printf("Error al abrir config\n");
        exit(EXIT_FAILURE);
    }

    return config;
}

void liberar_memoria(){

    if(memoria) free(memoria);
    if(config) config_destroy(config);
    if(logger) log_destroy(logger);
}