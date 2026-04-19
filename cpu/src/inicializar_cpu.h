#ifndef INICIALIZAR_CPU_H
#define INICIALIZAR_CPU_H

#include "gestor_cpu.h"

t_log* iniciar_logger_CPU(char* id, char* log_level);

t_config* abrir_config(char* archivo_config);

#endif