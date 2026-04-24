// sockets.h
#ifndef SOCKETS_H
#define SOCKETS_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <commons/log.h>
#include "protocolo.h"

int crear_conexion(char* ip, char* puerto);
int iniciar_servidor(char* puerto);
int aceptar_conexion(int fd_servidor);

int enviar_handshake(int fd, t_msg_tipo codigo, t_log* logger, char* modulo);
int recibir_confirmacion(int fd, t_msg_tipo* respuesta, t_log* logger, char* modulo);
int recibir_handshake(int fd, t_msg_tipo* codigo, t_log* logger);
int enviar_confirmacion(int fd, t_msg_tipo respuesta, t_log* logger);

#endif