#include "kernel_memory.h"
#include "conexiones_km.h"
#include "instrucciones_km.h"

int main(int argc, char* argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Uso: %s [Archivo Config]\n", *argv);
        return EXIT_FAILURE;
    }

    // 1. Cargar Configuración
    config = config_create(argv[1]);
    if (!config) {
        perror("No se pudo cargar la configuración");
        return EXIT_FAILURE;
    }

    puerto = config_get_string_value(config, "PUERTO_ESCUCHA");
    log_level_str = config_get_string_value(config, "LOG_LEVEL");

    // 2. Inicializar Logger
    logger = log_create("kernel_memory.log", "KERNEL_MEMORY", true, log_level_from_string(log_level_str));
    log_info(logger, "## Kernel Memory iniciado correctamente");

    // 3. Iniciar Servidor Multihilo
    int fd_servidor = iniciar_servidor(puerto);
    if (fd_servidor < 0) {
        log_error(logger, "Error al iniciar servidor en puerto %s", puerto);
        return EXIT_FAILURE;
    }
    log_info(logger, "## Servidor escuchando en puerto %s", puerto);

    // 4. Iniciar lista vacia de procesos
    km_init();

    // 5. Loop de conexiones concurrentes
    while (1) {
        int fd_cliente = aceptar_conexion(fd_servidor);
        if (fd_cliente < 0) continue;

        int* fd_ptr = malloc(sizeof(int));
        *fd_ptr = fd_cliente;

        pthread_t hilo;
        pthread_create(&hilo, NULL, atender_clientes_km, fd_ptr);
        pthread_detach(hilo);
    }

    log_destroy(logger);
    config_destroy(config);
    return 0;
}
