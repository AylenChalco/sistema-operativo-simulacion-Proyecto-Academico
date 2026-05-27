#ifndef INICIALIZAR_IO_H
#define INICIALIZAR_IO_H

#include "gestor_io.h"
#include "conexiones_io.h"


t_io_tipo parsear_tipo_io(const char* tipo_str);
int iniciar_io(char* config_path, char* tipo_str);
void finalizar_io(void);

#endif 