#ifndef SWAP_H
#define SWAP_H

#include "gestor_swap.h"

// VARIABLES ARCHIVO CONFIG
char* log_level;
char* ip;
char* puerto;
char* path;

// VARIABLES GLOBALES
t_log* logger;
t_config* config;
int fd_kernel_memory;
int fd_swap_file;
uint32_t block_size;
uint32_t swap_file_size;


// FUNCIONES
int iniciar_swap(char* config_path);
void esperar_peticiones_swap(void);
void finalizar_swap(void);

#endif