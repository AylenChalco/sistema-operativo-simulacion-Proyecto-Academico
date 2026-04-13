#include "cpu.h"

t_log*    logger;
t_config* config;

int main(int argc, char* argv[]) {

    char* config_path = argv[1];
    char* id = argv[2];

	char* ip_kernel;
	char* puerto_kernel;
    char* ip_memoria_stick;
    char* puerto_memoria_stick;
	

    /* ---------------- VALIDO LOS PARAMETROS ---------------- */

    if(argc < 3){
      fprintf(stderr, "ERROR: Faltan parametros. Terminando programa...\n");
      exit(EXIT_FAILURE);
}

    /* ---------------- LOGGING ---------------- */
    
    logger = iniciar_logger_CPU(id);


    /* ---------------- ARCHIVOS DE CONFIGURACION ---------------- */

    log_info(logger, "Intentando abrir archivo Config %s ...", config_path);

    config = abrir_config(config_path);

    // Leer IP/PUERTOS del config

    log_info(logger, "Cargado valores..");

    ip_kernel = config_get_string_value(config, "IP_KERNEL");
    puerto_kernel = config_get_string_value(config, "PUERTO_KERNEL");
    ip_memoria_stick = config_get_string_value(config, "IP_MEMORY_STICK");
    puerto_memoria_stick = config_get_string_value(config, "PUERTE_MEMORY_STICK");

    
    
    log_info(logger, "IP_KERNEL: %s", ip_kernel);
    log_info(logger, "PUERTO_KERNEL: %s", puerto_kernel);
    log_info(logger, "IP_MEMORY: %s", ip_memoria_stick);
    log_info(logger, "PUERTE_MEMORY_STICK: %s", puerto_memoria_stick);

    // 5. Conectar a Kernel
    // 6. Enviar handshake (CPU)

    // 7. Conectar a Memory
    // 8. Enviar handshake (CPU)

    liberar_memoria(logger, config);
    
    return 0;

}
t_config* abrir_config(char* archivo_config){

    config = config_create(archivo_config);
    if (config ==NULL) {

        log_error(logger, "No se encontró el archivo config %s", archivo_config);
        log_destroy(logger);
        exit(EXIT_FAILURE);
        
    }

    else{
        
        log_info(logger, "Archivo %s abierto exitosamente", archivo_config);
    }
    
    return config;
}


t_log* iniciar_logger_CPU(char* id)
{

    char path_archivo_log[50];
    char nombre_log[10];

    snprintf(path_archivo_log, sizeof(path_archivo_log), "cpu_%s.log", id);
    snprintf(nombre_log, sizeof(nombre_log), "CPU_%s", id);

	t_log* logger = log_create(path_archivo_log, nombre_log, true, LOG_LEVEL_INFO);

	if(logger == NULL){
		perror("Error al crear el archivo LOGGER");
        exit(EXIT_FAILURE);
	}
    else{
        log_info(logger, "Logger %s se ha iniciado exitosamente", id);
    }

	return logger;
}

void liberar_memoria(t_log* logger, t_config * config){

    log_info(logger, "Liberando Memoria...");

    if(logger!= NULL){
        log_destroy(logger);
    }

    if(config!= NULL){
        config_destroy(config);
    }
    
    
    
}