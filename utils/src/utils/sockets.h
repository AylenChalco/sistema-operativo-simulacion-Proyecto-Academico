#ifndef SOCKETS_H
#define SOCKETS_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

int crear_conexion(char* ip, int puerto);
int iniciar_servidor(int puerto);
int aceptar_conexion(int fd_servidor);

#endif

