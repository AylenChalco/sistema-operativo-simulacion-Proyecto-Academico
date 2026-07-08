#ifndef GESTOR_SWAP_H
#define GESTOR_SWAP_H

// BIBLIOTECAS QUE USA MODULO SWAP

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <utils/protocolo.h>
#include <utils/sockets.h>
#include <utils/serializacion.h>
#include <commons/config.h>
#include <commons/log.h>

// VARIABLES ARCHIVO CONFIG
extern char* log_level;
extern char* ip;
extern char* puerto;
extern char* path;

// VARIABLES GLOBALES
extern t_log* logger;
extern t_config* config;
extern int fd_kernel_memory;
extern int fd_swap_file;
extern uint32_t block_size;
extern uint32_t swap_file_size;


#endif