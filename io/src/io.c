#include "io.h"

#include <commons/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utils/protocolo.h>
#include <utils/sockets.h>

static t_log* logger = NULL; // global logger for the IO module.
static t_config* config = NULL; // global config pointer.
static int fd_kernel_scheduler = -1; // socket connected to Kernel Scheduler.
static t_io_tipo io_tipo = IO_INVALID; // stores the IO type in enum form.


t_io_tipo parsear_tipo_io(const char* tipo_str) {
    if (strcmp(tipo_str, "STDIN") == 0) 
        return IO_STDIN;
    if (strcmp(tipo_str, "STDOUT") == 0) 
        return IO_STDOUT;
    if (strcmp(tipo_str, "SLEEP") == 0) 
        return IO_SLEEP;
    return IO_INVALID;
}

int iniciar_io(char* config_path, char* tipo_str) {
    io_tipo = parsear_tipo_io(tipo_str);
    if (io_tipo == IO_INVALID) {
        fprintf(stderr, "Tipo de IO invalido: %s\n", tipo_str);
        return -1;
    }

    config = config_create(config_path);
    if (config == NULL) {
        fprintf(stderr, "No se pudo leer el archivo de configuracion: %s\n", config_path);
        return -1;
    }

    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");
    char* ip_kernel_scheduler = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    int puerto_kernel_scheduler = config_get_int_value(config, "PUERTO_KERNEL_SCHEDULER");


    char* archivo_log = "io.log";
    char* nombre_log = "IO";
    switch (io_tipo) {
    case IO_STDIN:
        archivo_log = "io_stdin.log";
        nombre_log = "STDIN";
        break;
    case IO_STDOUT:
        archivo_log = "io_stdout.log";
        nombre_log = "STDOUT";
        break;
    case IO_SLEEP:
        archivo_log = "io_sleep.log";
        nombre_log = "SLEEP";
        break;
    default:
        break;
    }

    logger = log_create(archivo_log, nombre_log, true, log_level_from_string(log_level_str));
    
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el logger\n");
        config_destroy(config);
        config = NULL;
        return -1;
    }

    log_info(logger, "Iniciando modulo IO de tipo %s", nombre_log);

    fd_kernel_scheduler = crear_conexion(ip_kernel_scheduler, puerto_kernel_scheduler);
    if (fd_kernel_scheduler < 0) {
        log_error(logger, "No se pudo conectar a Kernel Scheduler en %s:%d",
                  ip_kernel_scheduler, puerto_kernel_scheduler);
        return -1;
    }

    t_msg_tipo handshake = MSG_HANDSHAKE_IO; //Handshake que espera conexiones_ks.c
    if (send(fd_kernel_scheduler, &handshake, sizeof(t_msg_tipo), 0) != sizeof(t_msg_tipo)) {
        log_error(logger, "No se pudo enviar el handshake al Kernel Scheduler");
        return -1;
    }

    log_info(logger, "## Conectado a Kernel Scheduler");
    return 0;
}

void esperar_peticiones(void) {
    t_msg_tipo tipo_mensaje;

    while (1) {
        ssize_t bytes_recibidos = recv(
            fd_kernel_scheduler,
            &tipo_mensaje,
            sizeof(t_msg_tipo),
            MSG_WAITALL
        );

        if (bytes_recibidos == 0) {
            log_warning(logger, "Kernel Scheduler cerro la conexion");
            break;
        }

        if (bytes_recibidos < 0) {
            log_error(logger, "Error recibiendo peticiones del Kernel Scheduler");
            break;
        }

        log_info(logger, "Mensaje recibido desde Kernel Scheduler. Tipo: %u", tipo_mensaje);
    }
}

void finalizar_io(void) {
    if (fd_kernel_scheduler >= 0) {
        close(fd_kernel_scheduler);
        fd_kernel_scheduler = -1;
    }

    if (logger != NULL) {
        log_destroy(logger);
        logger = NULL;
    }

    if (config != NULL) {
        config_destroy(config);
        config = NULL;
    }
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Uso: %s [Archivo Config] [Tipo]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (iniciar_io(argv[1], argv[2]) != 0) {
        finalizar_io();
        return EXIT_FAILURE;
    }

    esperar_peticiones();
    finalizar_io();
    return EXIT_SUCCESS;
}
