#include "inicializar_cpu.h"


//DEVUELVE CONFIG ABIERTO
void abrir_config(char* archivo_config){

    printf("Intentando abrir CONFIG %s \n", archivo_config);

    config = config_create(archivo_config);
    if (config ==NULL) {

        perror("Error: No se encontró el archivo CONFIG");
        exit(EXIT_FAILURE);
        
    }
      
    printf("Archivo %s abierto exitosamente\n", archivo_config);
    
    
}

//DEVUELVE LOGGER ABIERTO
void iniciar_logger_CPU(char* id, char* log_level)
{
    printf("Intentando iniciar LOGGER %s \n", id);

    char path_archivo_log[50];
    char nombre_log[10];

    snprintf(path_archivo_log, sizeof(path_archivo_log), "cpu_%s.log", id);
    snprintf(nombre_log, sizeof(nombre_log), "# CPU %s", id);

	logger = log_create(path_archivo_log, nombre_log, true, log_level_from_string(log_level));

	if(logger == NULL){
		perror("Error al crear el archivo LOGGER");
        config_destroy(config);
        exit(EXIT_FAILURE);
	}
        
    log_info(logger, "Logger %s se ha iniciado exitosamente", id);

}