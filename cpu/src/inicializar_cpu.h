#ifndef INICIALIZAR_CPU_H
#define INICIALIZAR_CPU_H

#include "gestor_cpu.h"

int validar_id_cpu(char* str);
void iniciar_logger_CPU(char* id, char* log_level);
void abrir_config(char* archivo_config);
void liberar_memoria();
void destruir_stick_info(void* elemento);


#endif