#include "io.h"

#include <commons/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utils/protocolo.h>
#include <utils/sockets.h>

static t_log* logger = NULL; 
static t_config* config = NULL;
static int fd_kernel_scheduler = -1;
static t_io_tipo io_tipo = IO_INVALID;


t_io_tipo parsear_tipo_io(const char* tipo_str) {
    // convierte el string recibido en su enum correspondiente.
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

    // Abre el archivo de configuración
    config = config_create(config_path);
    if (config == NULL) {
        fprintf(stderr, "No se pudo leer el archivo de configuracion: %s\n", config_path);
        return -1;
    }

    // Lee del config los datos necesarios para conectarse al kernel scheduler.
    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");
    char* ip_kernel_scheduler = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    char* puerto_kernel_scheduler = config_get_string_value(config, "PUERTO_KERNEL_SCHEDULER");


    // Define nombre y archivo de log según el tipo de IO (provisional)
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

    // Creación del logger (un logger por cada tipo de IO)
    logger = log_create(archivo_log, nombre_log, true, log_level_from_string(log_level_str));
    
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el logger\n");
        config_destroy(config);
        config = NULL;
        return -1;
    }

    log_info(logger, "Iniciando modulo IO de tipo %s", nombre_log);


    // Conexión con kernel scheduler.
    fd_kernel_scheduler = crear_conexion(ip_kernel_scheduler, puerto_kernel_scheduler);
    if (fd_kernel_scheduler < 0) {
        log_error(logger, "No se pudo conectar a Kernel Scheduler en %s:%s",
                  ip_kernel_scheduler, puerto_kernel_scheduler);
        return -1;
    }

    t_msg_tipo handshake = MSG_HANDSHAKE_IO; //Handshake que espera conexiones_ks.c
    if (enviar_handshake(fd_kernel_scheduler, MSG_HANDSHAKE_IO, logger, "KERNEL SCHEDULER") < 0) {
        log_error(logger, "No se pudo enviar el handshake al Kernel Scheduler");
        close(fd_kernel_scheduler);
        fd_kernel_scheduler = -1;
        return -1;
    }

    //Respuesta de Kernel Scheduler
    t_msg_tipo respuesta;
    if (recibir_confirmacion(fd_kernel_scheduler, &respuesta, logger, "KERNEL SCHEDULER") < 0) {
        log_error(logger, "No se pudo recibir la respuesta del handshake desde Kernel Scheduler");
        close(fd_kernel_scheduler);
        fd_kernel_scheduler = -1;
        return -1;
    }
/*
    if (respuesta != MSG_OK) {
        log_error(logger, "Handshake invalido con Kernel Scheduler. Esperaba %u y recibi %u", MSG_HANDSHAKE_KERNEL_SCHEDULER, respuesta);
        close(fd_kernel_scheduler);
        fd_kernel_scheduler = -1;
        return -1;
    }*/

    log_info(logger, "## Conectado a Kernel Scheduler");
    return 0;
}

void esperar_peticiones(void) {
    t_msg_tipo tipo_mensaje;

    //Queda bloqueado esperando mensajes del kernel scheduler
    while (1) {
        ssize_t bytes_recibidos = recv(fd_kernel_scheduler, &tipo_mensaje, sizeof(t_msg_tipo), MSG_WAITALL);

        if (bytes_recibidos == 0) { // El kernel cerró la conexión
            log_warning(logger, "Kernel Scheduler cerro la conexion");
            break;
        }

        if (bytes_recibidos < 0) { // Ocurrió un error al recibir datos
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
