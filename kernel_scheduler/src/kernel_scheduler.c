#include <stdio.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>

t_log* logger;
t_config* config;

int main(int argc, char* argv[]) {

    if (argc < 3) {
        fprintf(stderr, "Uso: %s [Archivo Config] [Path Proceso Inicial]\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    char* config_path = argv[1];
    char* proceso_inicial = argv[2];

    // --- CONFIG ---
    config = config_create(config_path);
    if (config == NULL) {
        fprintf(stderr, "Error al leer config\n");
        exit(EXIT_FAILURE);
    }

    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");
    char* ip_memory = config_get_string_value(config, "IP_KERNEL_MEMORY");
    int puerto_memory = config_get_int_value(config, "PUERTO_KERNEL_MEMORY");
    int puerto_escucha = config_get_int_value(config, "PUERTO_ESCUCHA");

    // --- LOGGER ---
    logger = log_create("kernel_scheduler.log", "KERNEL", 1,
                        log_level_from_string(log_level_str));

    log_info(logger, "Iniciando Kernel Scheduler");
    log_info(logger, "Proceso inicial: %s", proceso_inicial);

    // --- CONEXION A MEMORY ---
    int fd_memory = crear_conexion(ip_memory, puerto_memory);
    if (fd_memory == -1) {
        log_error(logger, "No se pudo conectar a memoria");
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Conectado a memoria");

    // --- SERVIDOR ---
    int fd_servidor = iniciar_servidor(puerto_escucha);
    if (fd_servidor == -1) {
        log_error(logger, "Error al iniciar servidor");
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Servidor escuchando...");

    // --- Loop para aceptar conexiones ---
    while (1) {
        int cliente = aceptar_conexion(fd_servidor);

        if (cliente != -1) {
            log_info(logger, "Se conectó un cliente");
        }
    }

    
    log_destroy(logger);
    config_destroy(config);

    return 0;
}