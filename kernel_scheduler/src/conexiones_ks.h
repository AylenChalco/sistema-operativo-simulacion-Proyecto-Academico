#ifndef CONEXIONES_KS_H
#define CONEXIONES_KS_H

#include "gestor_ks.h"

typedef struct {
    int fd;
    t_io_tipo tipo;
} t_io_conectada;

extern t_list* cpus_conectadas;
extern t_list* ios_conectadas;
extern pthread_mutex_t mutex_ios;

void  conexiones_init();
void* atender_conexion(void* arg);
void  conexiones_destroy();

#endif