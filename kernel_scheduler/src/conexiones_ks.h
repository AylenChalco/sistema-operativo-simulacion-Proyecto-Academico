#ifndef CONEXIONES_KS_H
#define CONEXIONES_KS_H

#include <commons/collections/list.h>


#include <pthread.h>





extern t_list* cpus_conectadas;
extern t_list* ios_conectadas;

void  conexiones_init();
void* atender_conexion(void* arg);
void  conexiones_destroy();

#endif