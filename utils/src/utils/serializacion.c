#include "serializacion.h"
#include <sys/socket.h>

// --- Buffer ---
t_buffer* buffer_create(uint32_t size) {
    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size   = size;
    buffer->offset = 0;
    buffer->stream = malloc(size);
    return buffer;
}

void buffer_destroy(t_buffer* buffer) {
    free(buffer->stream);
    free(buffer);
}

void buffer_add(t_buffer* buffer, void* data, uint32_t size) {
    buffer->stream = realloc(buffer->stream, buffer->size + size);
    memcpy(buffer->stream + buffer->offset, data, size);
    buffer->offset += size;
    buffer->size   += size;
}

void buffer_read(t_buffer* buffer, void* data, uint32_t size) {
    memcpy(data, buffer->stream + buffer->offset, size);
    buffer->offset += size;
}

void buffer_add_uint32(t_buffer* buffer, uint32_t data) {
    buffer_add(buffer, &data, sizeof(uint32_t));
}

uint32_t buffer_read_uint32(t_buffer* buffer) {
    uint32_t data;
    buffer_read(buffer, &data, sizeof(uint32_t));
    return data;
}

void buffer_add_uint8(t_buffer* buffer, uint8_t data) {
    buffer_add(buffer, &data, sizeof(uint8_t));
}

uint8_t buffer_read_uint8(t_buffer* buffer) {
    uint8_t data;
    buffer_read(buffer, &data, sizeof(uint8_t));
    return data;
}

void buffer_add_string(t_buffer* buffer, char* string) {
    uint32_t len = strlen(string) + 1;
    buffer_add_uint32(buffer, len);
    buffer_add(buffer, string, len);
}

char* buffer_read_string(t_buffer* buffer) {
    uint32_t len = buffer_read_uint32(buffer);
    char* string = malloc(len);
    buffer_read(buffer, string, len);
    return string;
}

// --- Paquete ---
t_paquete* paquete_create(t_msg_tipo codigo) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo;
    paquete->buffer = buffer_create(0);
    return paquete;
}

void paquete_destroy(t_paquete* paquete) {
    if(paquete->buffer != NULL){
        buffer_destroy(paquete->buffer);}
    else{
        //NADA
    }
    free(paquete);
}

void paquete_enviar(t_paquete* paquete, int fd) {
    uint32_t total_size = sizeof(t_msg_tipo) + sizeof(uint32_t) + paquete->buffer->size;
    void* a_enviar = malloc(total_size);
    int offset = 0;

    memcpy(a_enviar + offset, &paquete->codigo_operacion, sizeof(t_msg_tipo));
    offset += sizeof(t_msg_tipo);
    memcpy(a_enviar + offset, &paquete->buffer->size, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(a_enviar + offset, paquete->buffer->stream, paquete->buffer->size);

    send(fd, a_enviar, total_size, 0);
    free(a_enviar);
}

t_paquete* paquete_recibir(int fd) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->buffer = malloc(sizeof(t_buffer));

    ssize_t bytes = recv(fd, &paquete->codigo_operacion, sizeof(t_msg_tipo), MSG_WAITALL);

    if(bytes <= 0) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    bytes = recv(fd, &paquete->buffer->size, sizeof(uint32_t), MSG_WAITALL);

    if(bytes <= 0) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    paquete->buffer->offset = 0;
    if(paquete->buffer->size > 0) {

        paquete->buffer->stream = malloc(paquete->buffer->size);

        bytes = recv(fd, paquete->buffer->stream, paquete->buffer->size, MSG_WAITALL);

        if(bytes <= 0) {
            free(paquete->buffer->stream);
            free(paquete->buffer);
            free(paquete);
            return NULL;
        }

    } else {

        paquete->buffer->stream = NULL;
    }

    return paquete;

}

// Recibe el tamaño y el contenido de un buffer, sin leer el código de operación.
t_buffer* buffer_recibir(int fd) {
    uint32_t size;

    if (recv(fd, &size, sizeof(uint32_t), MSG_WAITALL) <= 0) {
        return NULL;
    }

    t_buffer* buffer = buffer_create(size);

    if (recv(fd, buffer->stream, size, MSG_WAITALL) <= 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    return buffer;

}