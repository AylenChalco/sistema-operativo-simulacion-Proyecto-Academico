#ifndef CONEXIONES_CPU_H
#define CONEXIONES_CPU_H

#include "gestor_cpu.h"

int conectar_y_handshake_scheduler(char* ip, char* puerto);
int conectar_y_handshake_memory(char* ip, char* puerto);
int conectar_y_handshake_stick(char* ip, char* puerto);
void cerrar_conexiones();

#endif