#ifndef CPU_H
#define CPU_H

#include <stdio.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h>  // o donde tengas utils

// Variables globales (si las vas a usar en varios archivos)
extern t_log* logger;
extern t_config* config;


//FUNCIONES
t_config* abrir_config(char* archivo_config);
t_log* iniciar_logger_CPU(char* id, char* log_level);
void liberar_memoria(t_log* logger, t_config * config);
void cerrar_conexiones(int c_scheduler, int c_memory, int c_stick, t_log* logger);


#endif