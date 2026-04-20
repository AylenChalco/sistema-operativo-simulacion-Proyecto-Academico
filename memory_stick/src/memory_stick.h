#ifndef MEMORY_STICK_H
#define MEMORY_STICK_H

#include "gestor_memory_stick.h"
#include "conexiones_ms.h"


//funciones
t_config* iniciar_config(char* archivo_config);
void liberar_memoria();
int recibir_operacion(int fd);

#endif