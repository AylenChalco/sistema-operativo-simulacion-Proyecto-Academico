#ifndef IO_KS_H
#define IO_KS_H

#include "gestor_ks.h"
#include "conexiones_ks.h"

int enviar_sleep_a_io(uint32_t pid, uint32_t tiempo_ms);
int enviar_stdout_a_io(uint32_t pid, char* contenido, uint32_t tamanio);
int enviar_stdin_a_io(uint32_t pid, uint32_t cantidad, char** buffer_leido);

#endif