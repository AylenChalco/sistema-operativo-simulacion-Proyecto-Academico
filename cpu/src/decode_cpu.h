#ifndef DECODE_CPU_H
#define DECODE_CPU_H

#include "gestor_cpu.h"
t_instruccion decode(char* linea);
bool es_numero(char* texto);
bool es_registro(char* texto);
t_opcode convertir_opcode(char * registro);
t_registro_handler convertir_registro(char* registro);

#endif