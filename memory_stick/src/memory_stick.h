#ifndef MEMORY_STICK_H
#define MEMORY_STICK_H

#include "gestor_memory_stick.h"
#include "inicializar_memory_stick.h"
#include "conexiones_ms.h"

//variables globales
char* log_level_str;
char* ip_kernel_memory;
char* puerto_kernel_memory;
char* puerto_escucha;
t_log* logger;
t_config* config;
char* config_path;
void* memoria;
int tamanio_memoria;
pthread_mutex_t mutex_memoria = PTHREAD_MUTEX_INITIALIZER;

//funciones
void inicializar_memoria();
void liberar_memoria();
void liberar_recursos();
void cleanup();

#endif