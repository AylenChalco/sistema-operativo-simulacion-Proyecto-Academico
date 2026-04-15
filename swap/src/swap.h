#ifndef SWAP_H
#define SWAP_H

#include <commons/config.h>
#include <commons/log.h>
#include <stdint.h>

int iniciar_swap(char* config_path);
void esperar_peticiones_swap(void);
void finalizar_swap(void);

#endif