#ifndef IO_H
#define IO_H

#include "gestor_io.h"


// VARIABLES GLOBALES
char* log_level_str;
char* ip_kernel_scheduler;
char* puerto_kernel_scheduler;
t_log* logger; 
t_config* config;
int fd_kernel_scheduler;
t_io_tipo io_tipo;
char* archivo_log = "io.log";
char* nombre_log ;

// FUNCIONES
int iniciar_io(char* config_path, char* tipo_str);
void esperar_peticiones(void);
void finalizar_io(void);
t_io_tipo parsear_tipo_io(const char* tipo_str);

#endif