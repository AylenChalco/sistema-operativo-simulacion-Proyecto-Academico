#include "inicializar_cpu.h"


//DEVUELVE CONFIG ABIERTO
t_config* abrir_config(char* archivo_config){

    t_config* config = config_create(archivo_config);
    if (config ==NULL) {

        perror("Error: No se encontró el archivo CONFIG");
        exit(EXIT_FAILURE);
        
    }

    else{
        
        printf("Archivo %s abierto exitosamente\n", archivo_config);
    }
    
    return config;
}

//DEVUELVE LOGGER
t_log* iniciar_logger_CPU(char* id, char* log_level)
{

    char path_archivo_log[50];
    char nombre_log[10];

    snprintf(path_archivo_log, sizeof(path_archivo_log), "cpu_%s.log", id);
    snprintf(nombre_log, sizeof(nombre_log), "CPU_%s", id);

	t_log* logger = log_create(path_archivo_log, nombre_log, true, log_level_from_string(log_level));

	if(logger == NULL){
		perror("Error al crear el archivo LOGGER");
        config_destroy(config);
        exit(EXIT_FAILURE);
	}
    else{
        log_info(logger, "Logger %s se ha iniciado exitosamente", id);
    }

	return logger;
}