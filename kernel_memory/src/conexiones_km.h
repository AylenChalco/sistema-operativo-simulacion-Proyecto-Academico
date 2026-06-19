#ifndef CONEXIONES_KM_H
#define CONEXIONES_KM_H

#include "gestor_kernel_memory.h"
#include "instrucciones_km.h"

// FUNCIONES
void* atender_clientes_km(void* arg);

void km_registrar_memory_stick(fd_cliente,tam_memoria);

#endif