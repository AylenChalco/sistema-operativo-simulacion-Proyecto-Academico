#ifndef GESTOR_CPU_H
#define GESTOR_CPU_H

//ACA ESTAN TODAS LAS BIBLIOTECAS QUE USA MODULO CPU

#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h>
#include <utils/serializacion.h> 
#include <unistd.h>
#include <sys/socket.h>
#include <commons/string.h>
#include <ctype.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>

//ACA ESTAN LAS VARIABLES GLOBALES DE MODULO CPU

extern t_log* logger;
extern t_config* config;

extern int conexion_k_scheduler;
extern int conexion_k_memory;
extern int conexion_m_stick;

extern uint32_t * pid;
extern t_list* lista_sticks;

extern uint32_t tamanio_maximo_segmento;

typedef struct {
    uint32_t fd;
    char* puerto;
    uint32_t base;
    uint32_t tamanio;
} t_stick_info;

#endif
