#ifndef CICLO_CPU_H
#define CICLO_CPU_H

#include "gestor_cpu.h"
#include "fetch_cpu.h"
#include "decode_cpu.h"
#include "execute_cpu.h"
#include "conexiones_cpu.h"

/* ciclo cpu */
void ejecutar_ciclo_cpu(char* ip_stick, uint32_t id_cpu);
void ejecutar_proceso(t_contexto_ejecucion* contexto);

/* Contexto de ejecución */
bool solicitar_contexto_a_memory(uint32_t pid, t_contexto_ejecucion* contexto);

/* check interrupt */
bool check_interrupt(t_contexto_ejecucion* contexto);
void enviar_contexto_a_memory(t_contexto_ejecucion* contexto);
void avisar_interrupcion_a_scheduler(uint32_t pid, uint32_t motivo);
bool es_syscall(t_opcode opcode);

/* funciones auxiliares LOGS*/
char* armar_parametros(t_instruccion i);
char* registro_to_string(t_registro_handler reg);
char* opcode_to_string(t_opcode opcode);


#endif