#ifndef GESTOR_MEMORY_STICK_H
#define GESTOR_MEMORY_STICK_H

// BIBLIOTECAS QUE USA MODULO MEMORY STICK

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h> 
#include <unistd.h>
#include <sys/socket.h>

//variables archivo config
extern char* log_level_str;
extern char* ip_kernel_memory;
extern char* puerto_kernel_memory;
extern char* puerto_escucha;

//variables globales
extern t_log* logger;
extern t_config* config;
extern char* config_path;
extern void* memoria;
extern int tamanio_memoria;

typedef enum { //-------agregar en protocolo.h, pendiente
    LEER = 1,
    ESCRIBIR = 2
} op_code;

#endif