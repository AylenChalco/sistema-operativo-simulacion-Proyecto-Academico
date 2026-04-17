#include "cpu.h"
#include "conexiones.h"

#include <unistd.h>     // close, sleep

t_log*    logger;
t_config* config;

int main(int argc, char* argv[]) {

    char* config_path = argv[1];
    char* id = argv[2];

	char* ip_kernel_scheduler;
	char* puerto_kernel_scheduler;
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* log_level;
    char* ip_stick;
    char* puerto_stick;

    int conexion_k_scheduler =-1;
    int conexion_k_memory    =-1;
    int conexion_m_stick     =-1;
	

    /* ---------------- VALIDO LOS PARAMETROS ---------------- */

    if(argc < 3){
      fprintf(stderr, "Uso: %s [Archivo Config] [Identificador]\n", argv[0]);
      exit(EXIT_FAILURE);
}
    /* ---------------- ARCHIVOS DE CONFIGURACION ---------------- */

    printf("Intentando abrir CONFIG %s \n", config_path);

    config = abrir_config(config_path);

     /* ---------------- CARGAR VALORES DEL CONFIG ---------------- */

    printf("Cargado valores...\n");

    ip_kernel_scheduler = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    puerto_kernel_scheduler = config_get_string_value(config, "PUERTO_KERNEL_SCHEDULER");
    ip_kernel_memory = config_get_string_value(config, "IP_KERNEL_MEMORY");
    puerto_kernel_memory= config_get_string_value(config, "PUERTO_KERNEL_MEMORY");
    ip_stick = config_get_string_value(config, "IP_STICK");
    puerto_stick= config_get_string_value(config, "PUERTO_STICK");

    log_level = config_get_string_value(config, "LOG_LEVEL");
    

    printf("Carga de valores exitosa\n");
    /* ---------------- LOGGING ---------------- */
    
    logger = iniciar_logger_CPU(id, log_level) ;

    /* ---------------- MUESTRO DATOS POR PANTALLA PARA VALIDAR ---------------- */
    log_info(logger, "IP_KERNEL_SCHEDULER: %s", ip_kernel_scheduler);
    log_info(logger, "PUERTO_KERNEL_SCHEDULER: %s", puerto_kernel_scheduler);
    log_info(logger, "IP_KERNEL_MEMORY: %s", ip_kernel_memory);
    log_info(logger, "PUERTO_KERNEL_MEMORY: %s", puerto_kernel_memory);
    log_info(logger, "IP_MEMORY_STICK: %s", ip_stick);
    log_info(logger, "PUERTO_MEMORY_STICK: %s", puerto_stick);
    log_info(logger, "LOG_LEVEL: %s", log_level);

    /* ---------------- CONEXIONES ---------------- */

    // ---------------- KERNEL SCHEDULER ----------------

/*
    conexion_k_scheduler = conectar_y_handshake_scheduler(
        ip_kernel_scheduler,
        puerto_kernel_scheduler,
        logger
    );

    if (conexion_k_scheduler < 0) {
        log_error(logger, "Error con Kernel Scheduler");
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    // ---------------- KERNEL MEMORY ---------------- 

    conexion_k_memory = conectar_y_handshake_memory(ip_kernel_memory,puerto_kernel_memory,logger);

    if (conexion_k_memory < 0) {
        log_error(logger, "Error con Kernel Memory");
        cerrar_conexiones(conexion_k_scheduler, conexion_k_memory, conexion_m_stick, logger);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }
*/
    // ---------------- MEMORY STICK ----------------

    conexion_m_stick = conectar_y_handshake_stick(ip_stick,puerto_stick,logger);

    if (conexion_m_stick < 0) {
        log_error(logger, "Error con Memory Stick");
        cerrar_conexiones(conexion_k_scheduler, conexion_k_memory, conexion_m_stick, logger);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    /* ---------------- ESPERA 10 SEG ---------------- */
    sleep(10);

    /*Para que nunca se interrumpan, descomenta esto y comenta los 10 segundos*/
    /*
    while (1) {
    sleep(1);
    }*/
    //Para salir Ctrl+C
    
    

    /* ---------------- LIBERAR MEMORIA ---------------- */

    cerrar_conexiones(conexion_k_scheduler, conexion_k_memory, conexion_m_stick, logger);
    liberar_memoria(logger, config);

    
    return 0;

}


t_config* abrir_config(char* archivo_config){

    config = config_create(archivo_config);
    if (config ==NULL) {

        perror("Error: No se encontró el archivo CONFIG");
        exit(EXIT_FAILURE);
        
    }

    else{
        
        printf("Archivo %s abierto exitosamente\n", archivo_config);
    }
    
    return config;
}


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

void liberar_memoria(t_log* logger, t_config * config){

    log_info(logger, "Liberando Memoria...");

    if(logger!= NULL){
        log_destroy(logger);
    }

    if(config!= NULL){
        config_destroy(config);
    }
    
    
    
}

void cerrar_conexiones(int c_scheduler, int c_memory, int c_stick, t_log* logger){
    if (c_scheduler != -1) {
        close(c_scheduler);
        log_info(logger, "Conexion Kernel Scheduler cerrada");
    }

    if (c_scheduler != -1) {
        close(c_scheduler);
        log_info(logger, "Conexion Kernel Memory cerrada");
    }

    if (c_memory != -1) {
        close(c_memory);
        log_info(logger, "Conexion Memory Stick cerrada");
    }

} 

