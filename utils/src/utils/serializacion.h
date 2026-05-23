#ifndef SERIALIZACION_H
#define SERIALIZACION_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "protocolo.h"

typedef struct {
    uint32_t size;
    uint32_t offset;
    void*    stream;
} t_buffer;

typedef struct {
    t_msg_tipo  codigo_operacion;
    t_buffer*   buffer;
} t_paquete;

// --- Buffer ---
t_buffer* buffer_create(uint32_t size);
void      buffer_destroy(t_buffer* buffer);
void      buffer_add(t_buffer* buffer, void* data, uint32_t size);
void      buffer_read(t_buffer* buffer, void* data, uint32_t size);
void      buffer_add_uint32(t_buffer* buffer, uint32_t data);
uint32_t  buffer_read_uint32(t_buffer* buffer);
void      buffer_add_uint8(t_buffer* buffer, uint8_t data);
uint8_t   buffer_read_uint8(t_buffer* buffer);
void      buffer_add_string(t_buffer* buffer, char* string);
char*     buffer_read_string(t_buffer* buffer);

// --- Paquete ---
t_paquete* paquete_create(t_msg_tipo codigo);
void       paquete_destroy(t_paquete* paquete);
void       paquete_enviar(t_paquete* paquete, int fd);
t_paquete* paquete_recibir(int fd);
t_buffer* buffer_recibir(int fd);

#endif