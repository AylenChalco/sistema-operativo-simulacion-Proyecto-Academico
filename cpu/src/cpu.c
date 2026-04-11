#include "cpu.h"

t_log*    logger;
t_config* config;

int main(int argc, char* argv[]) {

    char* config_path = argv[1];
    char* id = argv[2];

    //saludar("cpu");


    logger = inicializar_logger_CPU(id);
    
    // 2. Iniciar config
    // --- CONFIG ---

    log_info(logger, "Archivo Config recibido: %s", config_path);

    //config = inicializar_config(config_path);

    log_destroy(logger);
    //config_destroy(config);

    


    // 3. Iniciar logger con ID

    //char nombre_log[30];
    //sprintf(nombre_log, "cpu_%s.log", id);


    // 4. Leer IP/PUERTOS del config

    // 5. Conectar a Kernel
    // 6. Enviar handshake (CPU)

    // 7. Conectar a Memory
    // 8. Enviar handshake (CPU)

    // 9. Loop infinito (para que no muera)

    
    
    
    return 0;

}
t_config* inicializar_config(char* archivo_config){
    config = config_create(archivo_config);
    if (!config) {

        log_error(logger, "Error al leer config en path: %s", archivo_config);
        exit(EXIT_FAILURE);
        free(logger);
    }

    else{
        log_info(logger, "Archivo Config %s creado exitosamente", archivo_config);
    }
    
    return config;
}


t_log* inicializar_logger_CPU(char* id)
{

    char nombre_log[50];
    snprintf(nombre_log, sizeof(nombre_log), "cpu_%s.log", id);

	t_log* logger = log_create(nombre_log, "CPU", true, LOG_LEVEL_INFO);

	if(logger == NULL){
		perror("Error al crear el archivo LOGGER");
        exit(EXIT_FAILURE);
	}
    else{
        log_info(logger, "Logger %s creado exitosamente", id);
    }

	return logger;
}