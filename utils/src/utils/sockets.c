#include "sockets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>

int crear_conexion(char* ip, char* puerto) {
    struct addrinfo hints, *server_info;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    int err = getaddrinfo(ip, puerto, &hints, &server_info);
    if (err != 0) {
        fprintf(stderr, "Error en getaddrinfo: %s\n", gai_strerror(err));
        return -1;
    }

    int fd = socket(server_info->ai_family,
                    server_info->ai_socktype,
                    server_info->ai_protocol);
    if (fd < 0) {
        perror("Error en socket");
        freeaddrinfo(server_info);
        return -1;
    }

    if (connect(fd, server_info->ai_addr, server_info->ai_addrlen) < 0) {
        perror("Error en connect");
        close(fd);
        freeaddrinfo(server_info);
        return -1;
    }

    freeaddrinfo(server_info);
    return fd;
}

int iniciar_servidor(char* puerto) {
    struct addrinfo hints, *server_info;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_PASSIVE;

    int err = getaddrinfo(NULL, puerto, &hints, &server_info);
    if (err != 0) {
        fprintf(stderr, "Error en getaddrinfo: %s\n", gai_strerror(err));
        return -1;
    }

    int fd = socket(server_info->ai_family,
                    server_info->ai_socktype,
                    server_info->ai_protocol);
    if (fd < 0) {
        perror("Error en socket");
        freeaddrinfo(server_info);
        return -1;
    }

    setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &(int){1}, sizeof(int));

    if (bind(fd, server_info->ai_addr, server_info->ai_addrlen) < 0) {
        perror("Error en bind");
        close(fd);
        freeaddrinfo(server_info);
        return -1;
    }

    if (listen(fd, SOMAXCONN) < 0) {
        perror("Error en listen");
        close(fd);
        freeaddrinfo(server_info);
        return -1;
    }

    freeaddrinfo(server_info);
    return fd;
}

int aceptar_conexion(int fd_servidor) {
    int fd = accept(fd_servidor, NULL, NULL);
    if (fd < 0) {
        perror("Error en accept");
        return -1;
    }
    return fd;
}