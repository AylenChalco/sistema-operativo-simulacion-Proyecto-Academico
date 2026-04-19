#ifndef CPU_H
#define CPU_H

#include "gestor_cpu.h"


//FUNCIONES
void liberar_memoria(t_log* logger, t_config * config);
void cerrar_conexiones(int c_scheduler, int c_memory, int c_stick, t_log* logger);


#endif