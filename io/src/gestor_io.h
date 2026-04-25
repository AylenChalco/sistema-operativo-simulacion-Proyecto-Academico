#ifndef GESTOR_IO_H
#define GESTOR_IO_H

//BIBLIOTECAS QUE USA MODULO IO

#include <commons/log.h>
#include <commons/config.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utils/protocolo.h>
#include <utils/sockets.h>

// variables archivo config
extern char* log_level_str;
extern char* ip_kernel_scheduler;
extern char* puerto_kernel_scheduler;

typedef enum {
    IO_STDIN,
    IO_STDOUT,
    IO_SLEEP,
    IO_INVALID
} t_io_tipo;

// variales globales
extern t_log* logger; 
extern t_config* config;
extern int fd_kernel_scheduler;
extern t_io_tipo io_tipo;
extern char* archivo_log;
extern char* nombre_log;


#endif

