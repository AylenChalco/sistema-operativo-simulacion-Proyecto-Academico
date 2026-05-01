#include "inicializar_memory_stick.h"

void inicializar_memory_stick(int argc, char* argv[]){
    /* ---------------- VALIDO LOS PARAMETROS ---------------- */
    if(argc < 3){
      fprintf(stderr, "ERROR: Faltan parametros. Terminando programa...\n");
      exit(EXIT_FAILURE);
      }
    //parametros de .bin
    config_path = argv[1];
    tamanio_memoria = atoi(argv[2]);

    inicializar_config();
    inicializar_logger();
    log_info(logger, "## Memory Stick iniciando...");
    log_info(logger, "## Tamanio de memoria: %d bytes", tamanio_memoria);
}
void inicializar_logger(){
    logger = log_create("memory_stick.log", "MEMORY_STICK", true, log_level_from_string(log_level_str));
    if (!logger) {
            fprintf(stderr, "Error al crear logger\n");
            config_destroy(config);
            exit(EXIT_FAILURE);
        }
    }
    
void inicializar_config(){
    config = config_create(config_path);

    if(config == NULL){
        printf("Error al abrir config\n");
        exit(EXIT_FAILURE);
    }

    log_level_str = config_get_string_value(config, "LOG_LEVEL");
    ip_kernel_memory = config_get_string_value(config, "IP_KERNEL_MEMORY");
    puerto_kernel_memory = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");
    puerto_escucha = config_get_string_value(config, "PUERTO_ESCUCHA");

}