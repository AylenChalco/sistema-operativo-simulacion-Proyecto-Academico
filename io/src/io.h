#ifndef IO_H
#define IO_H

#include <commons/config.h>
#include <commons/log.h>

typedef enum {
    IO_STDIN,
    IO_STDOUT,
    IO_SLEEP,
    IO_INVALID
} t_io_tipo;

int iniciar_io(char* config_path, char* tipo_str);
void esperar_peticiones(void);
void finalizar_io(void);
t_io_tipo parsear_tipo_io(const char* tipo_str);

#endif