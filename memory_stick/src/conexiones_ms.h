#ifndef CONEXIONES_MS_H
#define CONEXIONES_MS_H

#include "gestor_memory_stick.h"

// función que atiende cada CPU
void* atender_cpu(void* fd_ptr);
int recibir_operacion(int fd);


#endif