#ifndef MUTEX_H
#define MUTEX_H

#include <stdint.h>
#include <commons/collections/list.h>
#include <commons/collections/queue.h>
#include <pthread.h>
#include "planificador.h"

typedef struct {
    char*      nombre;
    t_proceso* dueño;        // proceso que lo tiene tomado, NULL si está libre
    t_queue*   cola_espera;  // procesos esperando este mutex
} t_mutex;

extern t_list*         mutexes_sistema;
extern pthread_mutex_t mutex_mutexes;

void mutex_init();
void mutex_create(t_proceso* proceso, char* nombre);
void mutex_lock(t_proceso* proceso, char* nombre);
void mutex_unlock(t_proceso* proceso, char* nombre);

#endif