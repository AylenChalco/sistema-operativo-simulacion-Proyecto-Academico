#ifndef CONEXIONES_CPU_H
#define CONEXIONES_CPU_H

#include "gestor_cpu.h"

int conectar_y_handshake_scheduler(char* ip, char* puerto);
int conectar_y_handshake_memory(char* ip, char* puerto);
int conectar_y_handshake_stick(char* ip, char* puerto);
void cerrar_conexiones();
void cerrar_conexiones_sticks(t_list* lista_sticks);
void enviar_id(uint32_t id, int socket, char* nombre_modulo);
t_list* solicitar_lista_sticks(int fd_kernel_memory);
bool conectar_a_sticks(t_list* lista_sticks, char* ip_stick, int id_cpu);
bool solicitar_tamanio_maximo_segmento(int fd_kernel_memory, uint32_t* tamanio);

#endif