#include "swap.h"

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#include <utils/protocolo.h>
#include <utils/sockets.h>

static t_log* logger = NULL;
static t_config* config = NULL;
static int fd_kernel_memory = -1;
static int fd_swap_file = -1;

static uint32_t block_size = 0;
static uint32_t swap_file_size = 0;

int iniciar_swap(char* config_path) {
    // === Config ===
    config = config_create(config_path);
    if (config == NULL) return -1;

    char* log_level = config_get_string_value(config, "LOG_LEVEL");
    char* ip = config_get_string_value(config, "IP_KERNEL_MEMORY");
    char* puerto = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");
    char* path = config_get_string_value(config, "SWAP_FILE_PATH");

    swap_file_size = config_get_int_value(config, "SWAP_FILE_SIZE");
    block_size = config_get_int_value(config, "BLOCK_SIZE");
    

    // === logger ===
    logger = log_create("swap.log", "SWAP", true, log_level_from_string(log_level));
    if (logger == NULL) return -1;


    // === Swap file ===
    fd_swap_file = open(path, O_CREAT | O_RDWR, 0644); //syscall que abre el archivo del path y devuelve su fd
    if (fd_swap_file < 0) return -1;

    if (ftruncate(fd_swap_file, swap_file_size) != 0) return -1; //Establece el tamaño del swap file


    // === Conexión a kernel memory ====
    fd_kernel_memory = crear_conexion(ip, puerto);
    if (fd_kernel_memory < 0) return -1;

    //Enviando handshake a Kernel Memory
    t_msg_tipo handshake = MSG_HANDSHAKE_SWAP;
    if (enviar_handshake(fd_kernel_memory, MSG_HANDSHAKE_SWAP, logger, "KERNEL MEMORY") < 0) {
        log_error(logger, "No se pudo enviar la informacion inicial a Kernel Memory");
        return -1;
    }

    //Recibiendo Handshake de Kernel Memory
    t_msg_tipo respuesta;

    if (recibir_confirmacion(fd_kernel_memory, &respuesta, logger, "KERNEL MEMORY") < 0) {
        log_error(logger, "No se pudo recibir el handshake de Kernel Memory");
        return -1;
    }

    //Enviando descripción del SWAP
    if (send(fd_kernel_memory, &block_size, sizeof(uint32_t), 0) <= 0 ||
        send(fd_kernel_memory, &swap_file_size, sizeof(uint32_t), 0) <= 0) {
        log_error(logger, "No se pudo enviar la metadata de SWAP");
        return -1;
    }

    log_info(logger, "## Conectado a Kernel Memory");
    return 0;
}


void esperar_peticiones_swap(void) {
    t_msg_tipo tipo_mensaje;

    while (1) { //Se mantiene escuchando 
        ssize_t bytes_recibidos = recv(fd_kernel_memory, &tipo_mensaje, sizeof(t_msg_tipo), MSG_WAITALL);

        if (bytes_recibidos == 0) {
            log_warning(logger, "Kernel Memory cerro la conexion");
            break;
        }

        if (bytes_recibidos < 0) {
            log_error(logger, "Error recibiendo mensajes de Kernel Memory");
            break;
        }

        log_info(logger, "Mensaje recibido desde Kernel Memory. Tipo: %u", tipo_mensaje);
    }
}


void finalizar_swap(void) {
    if (fd_kernel_memory >= 0) {
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
    }

    if (fd_swap_file >= 0) {
        close(fd_swap_file);
        fd_swap_file = -1;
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
    if (argc != 2) {
        fprintf(stderr, "Uso: %s [Archivo Config]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (iniciar_swap(argv[1]) != 0) {
        finalizar_swap();
        return EXIT_FAILURE;
    }

    esperar_peticiones_swap(); //Queda esperando por peticiones del Km

    finalizar_swap();
    return EXIT_SUCCESS;
}