#ifndef IO_KS_H
#define IO_KS_H

#include "gestor_ks.h"
#include "conexiones_ks.h"

int enviar_sleep_a_io(uint32_t pid, uint32_t tiempo_ms);
int enviar_stdout_a_io(uint32_t pid, const void* contenido, uint32_t tamanio);
int enviar_stdin_a_io(uint32_t pid, uint32_t dir_logica, uint32_t tamano);
int solicitar_lectura_stdout_a_km(uint32_t pid, uint32_t direccion, uint32_t tamanio);
int solicitar_escritura_stdin_a_km(uint32_t pid, uint32_t direccion, uint32_t tamanio, const void* contenido);
void atender_io(int fd_cliente, t_io_tipo tipo);
void io_agregar(int fd, t_io_tipo tipo);

#endif