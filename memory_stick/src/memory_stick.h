#ifndef MEMORY_STICK_H
#define MEMORY_STICK_H

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h>
#include "conexiones_ms.h"

typedef enum { //-------agregar en protocolo.h, pendiente
    LEER = 1,
    ESCRIBIR = 2
} op_code;

//variables globales
extern t_log*    logger;
extern t_config* config;
extern void* memoria;
extern int tamanio_memoria;


//funciones
t_config* iniciar_config(char* archivo_config);
void liberar_memoria();
int recibir_operacion(int fd);

#endif