#ifndef CONEXIONES_CPU_H
#define CONEXIONES_CPU_H

#include "gestor_cpu.h"

//Conexion kernel y memory
int conectar_y_handshake_scheduler(char* ip, char* puerto);
int conectar_y_handshake_memory(char* ip, char* puerto);

//Conexion sticks
t_list* solicitar_lista_sticks(int fd_kernel_memory);
bool conectar_todas_las_sticks(t_list* lista_sticks, char* ip_stick, int id_cpu);
bool actualizar_lista_sticks(int fd_kernel_memory, char* ip_stick, uint32_t id_cpu);
bool solicitar_tamanio_maximo_segmento(int fd_kernel_memory, uint32_t* tamanio);
int conectar_memory_stick(t_stick_info* stick, char* ip_stick);

//Cierre conexiones
void cerrar_conexiones();
void cerrar_conexiones_sticks(t_list* lista_sticks);

//Envio id a modulos
void enviar_id(uint32_t id, int socket, char* nombre_modulo);

#endif