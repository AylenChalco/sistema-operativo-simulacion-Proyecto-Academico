#ifndef EXECUTE_CPU_H
#define EXECUTE_CPU_H

#include "gestor_cpu.h"
#include "mmu_cpu.h"

/* execute */
bool execute(t_instruccion* instruccion, t_contexto_ejecucion* contexto, bool* hubo_segmentation_fault);

/* helpers registros */
t_registro obtener_registro(t_contexto_ejecucion* contexto, t_registro_handler reg);
uint32_t leer_registro(t_contexto_ejecucion* contexto, t_registro_handler reg);

void escribir_registro(t_contexto_ejecucion* contexto, t_registro_handler reg, uint32_t valor);

/* instrucciones */
void ejecutar_set(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
void ejecutar_sum(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
void ejecutar_sub(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
bool ejecutar_jnz(t_instruccion* instruccion, t_contexto_ejecucion* contexto);

bool ejecutar_mov_in(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
bool ejecutar_mov_out(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
bool ejecutar_copy_mem(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
bool ejecutar_init_proc(t_instruccion* instruccion, t_contexto_ejecucion* contexto);

bool ejecutar_syscall(t_instruccion* instruccion, t_contexto_ejecucion* contexto);

#endif