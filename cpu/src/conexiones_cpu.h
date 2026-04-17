#ifndef CONEXIONES_CPU_H
#define CONEXIONES_CPU_H

#include <commons/log.h>


int conectar_y_handshake_scheduler(char* ip, char* puerto, t_log* logger);
int conectar_y_handshake_memory(char* ip, char* puerto, t_log* logger);
int conectar_y_handshake_stick(char* ip, char* puerto, t_log* logger);

#endif