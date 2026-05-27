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

// VARIABLES ARCHIVO CONFIG
extern char* puerto;
extern char* log_level_str;

// VARIABLES GLOBALES
extern t_log* logger;
extern t_config* config;


#endif