#ifndef GESTOR_KERNEL_MEMORY_H
#define GESTOR_KERNEL_MEMORY_H

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h>
#include <utils/serializacion.h>
#include <errno.h>

// VARIABLES ARCHIVO CONFIG
extern char* puerto;
extern char* log_level_str;

// VARIABLES GLOBALES
extern t_log* logger;
extern t_config* config;

typedef struct {
    int fd;
    uint32_t base_global;
    uint32_t tamanio;
    char* puerto;
    uint32_t largo_puerto;
    pthread_mutex_t mutex_socket; //Para que solo un hilo de km use simultaneamente el mismo socket
} t_memory_stick;

extern t_list* lista_memory_sticks;
extern pthread_mutex_t mutex_memory_sticks;




#endif