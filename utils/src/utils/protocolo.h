#ifndef PROTOCOLO_H
#define PROTOCOLO_H

#include <stdint.h>

typedef uint32_t t_msg_tipo;

typedef enum {
    MSG_HANDSHAKE_CPU,
    MSG_HANDSHAKE_IO,
    MSG_HANDSHAKE_KM,
    MSG_HANDSHAKE_KERNEL_SCHEDULER,
    MSG_HANDSHAKE_MEMORY_STICK,
    MSG_HANDSHAKE_SWAP,
    // faltarian los hs de los otros modulos..
    MSG_OK,
    MSG_RECHAZADO,
} t_msg_codigo;

typedef struct {
    t_msg_tipo tipo;
    int        payload_size;
} t_msg_header;

#endif