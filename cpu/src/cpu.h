#ifndef CPU_H
#define CPU_H

#include "gestor_cpu.h"

void terminar_programa();
char* opcode_to_string(t_opcode opcode);
char* registro_to_string(t_registro_handler reg);

#endif