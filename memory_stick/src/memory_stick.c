#include "memory_stick.h"
/* ESTA 8000 el anillado*/

int main(int argc, char* argv[]) {

    /*---------------- INICIALIZO MEMORY STICK ----------------*/
    inicializar_memory_stick(argc,argv);

    /*---------------- RESERVO MEMORIA ----------------*/
    inicializar_memoria();

    /*---------------- CONEXION A CPUs (SERVIDOR) ----------------*/
    int fd_servidor = iniciar_servidor_cpu();
    if (fd_servidor < 0){
        cleanup();
        exit(EXIT_FAILURE);
    }
    
    /*---------------- CONEXION A KERNEL MEMORY (CLIENTE) ----------------*/
    int fd_kernel = conectar_kernel_memory();
    if (fd_kernel < 0){
        cleanup();
        exit(EXIT_FAILURE);
    }
    /*---------------- MONITOREA SI KERNEL MEMORY ESTÁ CONECTADO ----------------*/
    iniciar_escucha_kernel(fd_kernel);

    /*---------------- LOOP PRINCIPAL ----------------*/
    esperar_cpus(fd_servidor);


    cleanup();
}

void inicializar_memoria() {
    memoria = malloc(tamanio_memoria);

    if(memoria == NULL){
        log_error(logger, "Error al reservar memoria");
        cleanup();
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Memoria reservada: %d bytes", tamanio_memoria);
}

void liberar_memoria(){
    if(memoria){
        free(memoria);
        memoria = NULL;
    }
}

void liberar_recursos(){
    if(config){
        config_destroy(config);
        config = NULL;
    }
    if(logger){
        log_destroy(logger);
        logger = NULL;
    }
}

void cleanup(){
    liberar_memoria();
    liberar_recursos();
}

