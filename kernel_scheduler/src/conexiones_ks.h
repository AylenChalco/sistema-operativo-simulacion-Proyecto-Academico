#ifndef KERNEL_MEMORY_H
#define KERNEL_MEMORY_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h>

// Variables globales para ser accedidas desde conexiones_km.c
extern t_log* logger;
extern t_config* config;

#endif