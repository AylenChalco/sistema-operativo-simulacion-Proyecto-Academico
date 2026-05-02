#ifndef CONEXIONES_MS_H
#define CONEXIONES_MS_H

#include "gestor_memory_stick.h"

int conectar_kernel_memory();
void* escuchar_kernel(void* arg);
void iniciar_escucha_kernel(int fd_kernel);
int iniciar_servidor_cpu();
void* atender_cpu(void* fd_ptr);
int recibir_operacion(int fd);
void esperar_cpus(int fd_servidor);

#endif