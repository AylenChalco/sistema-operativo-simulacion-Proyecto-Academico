#ifndef INSTRUCCIONES_KM_H
#define INSTRUCCIONES_KM_H

#include "gestor_kernel_memory.h"

// Mapeo un PID a la lista de instrucciones
typedef struct {
    uint32_t pid;
    t_list*  instrucciones;  // lista de char*
} t_proceso_km;

// Lista global de procesos
extern t_list*          lista_procesos_km;
extern pthread_mutex_t  mutex_procesos_km;

void km_init();
void km_crear_proceso(uint32_t pid, char* path_relativo);
char* km_get_instruccion(uint32_t pid, uint32_t pc);

#endif