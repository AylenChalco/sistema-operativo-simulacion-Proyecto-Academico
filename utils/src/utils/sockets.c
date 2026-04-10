#include "sockets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int crear_conexion(char* ip, int puerto) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("Error en socket");
        return -1;
    }

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(puerto);
    addr.sin_addr.s_addr = inet_addr(ip);

    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("Error en connect");
        close(fd);
        return -1;
    }

    return fd;
}

int iniciar_servidor(int puerto) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("Error en socket");
        return -1;
    }

    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(puerto);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("Error en bind");
        close(fd);
        return -1;
    }

    if (listen(fd, 10) < 0) {
        perror("Error en listen");
        close(fd);
        return -1;
    }

    return fd;
}

int aceptar_conexion(int fd_servidor) {
    struct sockaddr_in addr;
    socklen_t len = sizeof(addr);

    int fd = accept(fd_servidor, (struct sockaddr*)&addr, &len);
    if (fd < 0) {
        perror("Error en accept");
        return -1;
    }

    return fd;
}