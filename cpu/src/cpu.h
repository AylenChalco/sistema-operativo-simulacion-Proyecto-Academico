#ifndef CPU_H
#define CPU_H

#include "gestor_cpu.h"

//Pasar a utils en caso que corresponda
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


//FUNCIONES
int parsear_id_cpu(char* str);
void terminar_programa();
void liberar_memoria();
void cerrar_conexiones();


#endif