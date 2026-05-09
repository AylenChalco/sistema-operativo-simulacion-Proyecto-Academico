#ifndef PROTOCOLO_H
#define PROTOCOLO_H

#include <stdint.h>
#include <stdbool.h>

typedef uint32_t t_msg_tipo;

typedef enum {
    // Handshakes
    MSG_HANDSHAKE_CPU,
    MSG_HANDSHAKE_IO,
    MSG_HANDSHAKE_KM,
    MSG_HANDSHAKE_KERNEL_SCHEDULER,
    MSG_HANDSHAKE_MEMORY_STICK,
    MSG_HANDSHAKE_SWAP,

    // Respuestas generales
    MSG_OK,
    MSG_RECHAZADO,

    // Pedidos de Kernel Scheduler a IO
    MSG_IO_SLEEP,
    MSG_IO_STDIN,
    MSG_IO_STDOUT,

    // Notificacion de fin de IO
    MSG_IO_FIN,

    // Pedido de memoria libre del KS al KM
    MSG_CONSULTAR_MEMORIA_LIBRE,
    MSG_FETCH_INSTRUCCION,
    MSG_CREAR_PROCESO,    
} t_msg_codigo;

typedef enum {
    IO_STDIN,
    IO_STDOUT,
    IO_SLEEP,
    IO_INVALID
} t_io_tipo;
typedef struct {
    t_msg_tipo tipo;
    int        payload_size;
} t_msg_header;


typedef enum{
    BASE,
    LIMITE,
    PC,
    AX,
    BX,
    CX,
    DX,
    EAX,
    EBX,
    ECX,
    EDX,
    SI,
    DI,
} t_registro_handler;

typedef struct {
    uint8_t AX;
    uint8_t BX;
    uint8_t CX;
    uint8_t DX;

    uint32_t EAX;
    uint32_t EBX;
    uint32_t ECX;
    uint32_t EDX;

    uint32_t SI;
    uint32_t DI;

    uint32_t PC;
    uint32_t BASE;
    uint32_t LIMITE;
} t_registros_cpu;

typedef enum {
    NOOP,
    SET,
    MOV_IN,
    MOV_OUT,
    SUM,
    SUB,
    JNZ,
    COPY_MEM
} t_opcode;

typedef struct {
    t_opcode opcode;

    t_registros_cpu reg1;
    t_registros_cpu reg2;

    uint32_t valor;   // inmediato (SET, JNZ)
} t_instruccion;

typedef struct{
        uint32_t base;
        uint32_t desplazamiento;
        bool segmentation_fault;
    } t_direccion_fisica;

//CREAR ESTRUCTURA PARA T_contexto

typedef enum { //estructura para operaciones de memory_stick - cpu
    LEER = 1,
    ESCRIBIR = 2
} op_ms_code;

#endif