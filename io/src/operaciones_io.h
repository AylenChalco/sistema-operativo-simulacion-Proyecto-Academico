#ifndef OPERACIONES_IO_H
#define OPERACIONES_IO_H

#include "gestor_io.h"

int manejar_sleep(uint32_t pid, uint32_t tiempo_ms);
int manejar_stdin(uint32_t pid, uint32_t cantidad, char** buffer_leido);
int manejar_stdout(uint32_t pid, char* contenido, uint32_t tamanio);

#endif