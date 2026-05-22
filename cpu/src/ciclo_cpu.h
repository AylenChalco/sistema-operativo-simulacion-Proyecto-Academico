#ifndef CICLO_CPU_H
#define CICLO_CPU_H

#include "gestor_cpu.h"

/* ciclo cpu */
void ejecutar_ciclo_cpu();
void ejecutar_proceso(t_contexto_ejecucion* contexto);

/* fetch */
char* fetch(t_contexto_ejecucion* contexto);

/* execute */
bool execute(t_instruccion* instruccion, t_contexto_ejecucion* contexto);

/* helpers registros */
t_registro obtener_registro(t_contexto_ejecucion* contexto, t_registro_handler reg);
uint32_t leer_registro(t_contexto_ejecucion* contexto, t_registro_handler reg);

void escribir_registro(t_contexto_ejecucion* contexto, t_registro_handler reg, uint32_t valor);

/* instrucciones */
void ejecutar_set(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
void ejecutar_sum(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
void ejecutar_sub(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
bool ejecutar_jnz(t_instruccion* instruccion, t_contexto_ejecucion* contexto);

void ejecutar_mov_in(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
void ejecutar_mov_out(t_instruccion* instruccion, t_contexto_ejecucion* contexto);
void ejecutar_copy_mem(t_instruccion* instruccion, t_contexto_ejecucion* contexto);

bool ejecutar_syscall(t_instruccion* instruccion, t_contexto_ejecucion* contexto);

/* check interrupt */
bool check_interrupt(t_contexto_ejecucion* contexto);
void enviar_contexto_a_memory(t_contexto_ejecucion* contexto);
void avisar_interrupcion_a_scheduler(uint32_t pid, uint32_t motivo);
bool es_syscall(t_opcode opcode);

/*Funcion de prueba*/
t_contexto_ejecucion hardcodear_contexto_de_prueba(uint32_t pid_recibido);

char* registro_to_string(t_registro_handler reg);
char* opcode_to_string(t_opcode opcode);


#endif