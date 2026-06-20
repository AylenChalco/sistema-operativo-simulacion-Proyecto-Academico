#ifndef PROTOCOLO_H
#define PROTOCOLO_H

#include <stdint.h>
#include <stdbool.h>
#include <commons/collections/list.h>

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

    // CPU - KM 
    MSG_SOLICITAR_LISTA_STICKS,  
    MSG_LISTA_STICKS,              

    MSG_MOV_IN,
    MSG_MOV_OUT,
    MSG_COPY_MEM,
    MSG_ACTUALIZAR_CONTEXTO,

    // CPU - KS 
    MSG_MEM_ALLOC,
    MSG_MEM_FREE,

    // Syscalls generales CPU <-> KS 
    MSG_MUTEX_CREATE,
    MSG_MUTEX_LOCK,
    MSG_MUTEX_UNLOCK,
    MSG_INIT_PROC,
    MSG_EXIT,

    MSG_SYSCALL_KERNEL,

    // Interrupciones
    MSG_INTERRUPCION,
    MSG_SEG_FAULT,

    // Memoria
    MSG_MEMORIA_DISPONIBLE,    
    MSG_MEMORIA_CORRUPTA,      // BSOD
    MSG_FIN_COMPACTACION,   
    MSG_DESALOJO_CONFIRMADO,
    MSG_INICIAR_COMPACTACION,  

    // Accesos de IO a memoria
    MSG_KM_LEER_DATOS,
    MSG_KM_ESCRIBIR_DATOS,

    // Operaciones entre Kernel Memory y Memory Stick
    MSG_REGISTRAR_STICK,
    MSG_MS_LEER_DATOS,
    MSG_MS_ESCRIBIR_DATOS,

    // Ejecución
    MSG_EJECUTAR_PROCESO,  

    // Suspensión
    MSG_SUSPENDER_PROCESO,     // KS pide a KM que mueva segmentos a swap
    MSG_DES_SUSPENDER_PROCESO,  // KS pide a KM que traiga segmentos desde swap

    // Contexto de ejecución
    MSG_SOLICITAR_CONTEXTO, // CPU solicita su contexto de ejecución a Kernel Memory

    // Configuración compartida entre CPU y Kernel Memory
    MSG_SOLICITAR_TAMANIO_MAX_SEGMENTO,
    MSG_TAMANIO_MAX_SEGMENTO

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
    DI
} t_registro_handler;

typedef struct {
    uint8_t REG_AX;
    uint8_t REG_BX;
    uint8_t REG_CX;
    uint8_t REG_DX;

    uint32_t REG_EAX;
    uint32_t REG_EBX;
    uint32_t REG_ECX;
    uint32_t REG_EDX;

    uint32_t REG_SI;
    uint32_t REG_DI;

    uint32_t REG_PC;

} t_registros_cpu;

typedef struct { //para trabajar con registros segun su tamanio uint8 o unit32
    void* registro;
    int tamanio;
} t_registro;

typedef enum {
    //INSTRU. de CPU
    NOOP,
    SET,
    MOV_IN,
    MOV_OUT,
    SUM,
    SUB,
    JNZ,
    COPY_MEM,


    //SYSCALLS (Resueltas por Kernel)
    MUTEX_CREATE,
    MUTEX_LOCK,
    MUTEX_UNLOCK,
    MEM_ALLOC,
    MEM_FREE,
    SLEEP,
    STDOUT,
    STDIN,
    INIT_PROC,
    EXIT,
} t_opcode;

typedef struct {
    t_opcode opcode;

    t_registro_handler reg1;
    t_registro_handler reg2;

    uint32_t valor1;// inmediato (SET, JNZ)
    uint32_t valor2;  

    char* archivo;
    char* nombre_mutex;

} t_instruccion;

typedef struct {
    uint32_t id;
    uint32_t base;
    uint32_t limite;
} t_segmento;

typedef struct{
        //uint32_t base;
        //uint32_t desplazamiento;
        uint32_t direccion_fisica;
        bool segmentation_fault;
    } t_direccion_fisica;

//Solo hay una declaracion de contexto-ejecucion. Cada ves que haya una instru. de CPU, se modificara esta variable
typedef struct {
    uint32_t pid;
    t_registros_cpu registros;
    t_list* tabla_segmentos;
} t_contexto_ejecucion;


#endif