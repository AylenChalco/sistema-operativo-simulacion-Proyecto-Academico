#include "memory_stick.h"
/* ESTA 8000 el anillado*/

int main(int argc, char* argv[]) {

    /* ---------------- VALIDO LOS PARAMETROS ---------------- */

    if(argc < 3){
      fprintf(stderr, "ERROR: Faltan parametros. Terminando programa...\n");
      exit(EXIT_FAILURE);
      }

    config_path = argv[1];//parametros de .bin
    tamanio_memoria = atoi(argv[2]);

    /*---------------- INICIALIZO MEMORY STICK ------------*/
    inicializar_memory_stick();

    /*----------------RESERVO MEMORIA------------*/
    inicializar_memoria();

    /*----------- CONEXION A KERNEL MEMORY (CLIENTE) ---------------*/
    int fd_kernel = conectar_kernel_memory();
    if (fd_kernel < 0){
        exit(EXIT_FAILURE);
    }
    /*------------ CONEXION A CPUs (SERVIDOR) -----------------*/
    int fd_servidor = iniciar_servidor_cpu();
    if (fd_servidor < 0){
        exit(EXIT_FAILURE);
    }
    /*-----------LOOP PRINCIPAL---------*/
    esperar_cpus(fd_servidor);

    liberar_memoria();
}

void inicializar_memoria() {
    memoria = malloc(tamanio_memoria);

    if(memoria == NULL){
        log_error(logger, "Error al reservar memoria");
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Memoria reservada: %d bytes", tamanio_memoria);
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