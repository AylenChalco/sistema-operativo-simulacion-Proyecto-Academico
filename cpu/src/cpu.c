#include "cpu.h"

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

    int conexion_k_scheduler;
    int conexion_k_memory;
    int conexion_m_stick;
	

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

    //1. Kernel
    
    conexion_k_scheduler = crear_conexion(ip_kernel_scheduler, puerto_kernel_scheduler);
    
    if (conexion_k_scheduler < 0) { 
        log_error(logger, "Fallo conexion a Kernel SCHEDULER en %s:%s", ip_kernel_scheduler, puerto_kernel_scheduler);
        liberar_memoria(logger, config);
        return EXIT_FAILURE; }

    log_info(logger, "Conectado a Kernel Scheduler correctamente");

    /* ---------------- HANDSHAKE ---------------- */

    t_msg_tipo hs = MSG_HANDSHAKE_CPU;
    t_msg_tipo respuesta;

    log_info(logger, "Enviando handshake a Kernel Sheduler");

    send(conexion_k_scheduler, &hs, sizeof(t_msg_tipo), 0);
    log_info(logger, "Handshake enviado a Kernel Scheduler");

    if (send(conexion_k_scheduler, &hs, sizeof(t_msg_tipo), 0) <= 0) {
        log_error(logger, "Error enviando handshake a Kernel Scheduler");
        close(conexion_k_scheduler);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    log_info(logger, "Handshake enviado correctamente, esperando respuesta...");

    int bytes = recv(conexion_k_scheduler, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);

    if (bytes <= 0) {
        log_error(logger, "Error recibiendo handshake de Kernel Scheduler (bytes: %d)", bytes);
        close(conexion_k_scheduler);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    log_info(logger, "Respuesta de handshake recibida: %d", respuesta);
    

    // 2. Kernel Memory

    conexion_k_memory = crear_conexion(ip_kernel_memory, puerto_kernel_memory);

    if (conexion_k_memory< 0) { 
        log_error(logger, "Fallo conexion a Kernel MEMORY en %s:%s", ip_kernel_memory, puerto_kernel_memory); 
        liberar_memoria(logger, config);
        return EXIT_FAILURE; }

    log_info(logger, "Conexion establecida con Kernel Memory");

    /* ---------------- HANDSHAKE ---------------- */

    t_msg_tipo hs = MSG_HANDSHAKE_CPU;
    t_msg_tipo respuesta;

    log_info(logger, "Enviando handshake a Kernel Memory");

    if (send(conexion_k_memory, &hs, sizeof(t_msg_tipo), 0) <= 0) {
        log_error(logger, "Error enviando handshake a Memory Stick");
        close(conexion_k_memory);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    log_info(logger, "Handshake enviado correctamente, esperando respuesta...");

    int bytes = recv(conexion_k_memory, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);

    if (bytes <= 0) {
        log_error(logger, "Error recibiendo handshake de Kernel Memory (bytes: %d)", bytes);
        close(conexion_k_memory);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    log_info(logger, "Respuesta de handshake recibida: %d", respuesta);

    

    //3. Memory Stick 
    conexion_m_stick = crear_conexion(ip_stick, puerto_stick);

    if (conexion_m_stick < 0) { 
        log_error(logger, "Fallo conexion a Memory Stick en %s:%s", ip_stick, puerto_stick); 
        liberar_memoria(logger, config);
        return EXIT_FAILURE; 
    }

    log_info(logger, "Conexion establecida con Memory Stick - FD: %d", conexion_m_stick);

    /* ---------------- HANDSHAKE ---------------- */

    t_msg_tipo hs = MSG_HANDSHAKE_CPU;
    t_msg_tipo respuesta;

    log_info(logger, "Enviando handshake a Memory Stick");

    if (send(conexion_m_stick, &hs, sizeof(t_msg_tipo), 0) <= 0) {
        log_error(logger, "Error enviando handshake a Memory Stick");
        close(conexion_m_stick);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    log_info(logger, "Handshake enviado correctamente, esperando respuesta...");

    int bytes = recv(conexion_m_stick, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);

    if (bytes <= 0) {
        log_error(logger, "Error recibiendo handshake de Memory Stick (bytes: %d)", bytes);
        close(conexion_m_stick);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    log_info(logger, "Respuesta de handshake recibida: %d", respuesta);

    // ---------------- VALIDACION ----------------
/*
    if (respuesta != MSG_HANDSHAKE_OK) {
        log_error(logger, "Handshake rechazado por Memory Stick");
        close(conexion_m_stick);
        liberar_memoria(logger, config);
        return EXIT_FAILURE;
    }

    log_info(logger, "Handshake exitoso con Memory Stick");*/

    /* ---------------- ESPERA 10 SEG ---------------- */
    sleep(10);

    /*Para que nunca se interrumpan, descomenta esto y comenta los 10 segundos*/
    /*
    while (1) {
    sleep(1);
    }*/
    //Para salir Ctrl+C
    
    

    /* ---------------- LIBERAR MEMORIA ---------------- */

    //close(conexion_k_scheduler);
    //close(conexion_k_memory);
    close(conexion_m_stick);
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