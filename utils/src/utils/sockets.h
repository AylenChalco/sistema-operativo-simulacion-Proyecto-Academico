// sockets.h
#ifndef SOCKETS_H
#define SOCKETS_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

int crear_conexion(char* ip, char* puerto);
int iniciar_servidor(char* puerto);
int aceptar_conexion(int fd_servidor);

#endif