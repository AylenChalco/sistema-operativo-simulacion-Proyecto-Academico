#include "sockets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>
#include "protocolo.h"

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

/* ---------------- PARA CLIENTE ---------------- */

/* ---------------- ENVIAR_HANDSHAKE_A_SERVIDOR ---------------- */
int enviar_handshake(int fd, t_msg_tipo codigo, t_log* logger, char* modulo) {
    if (send(fd, &codigo, sizeof(t_msg_tipo), 0) <= 0) {
        log_error(logger, "Error enviando handshake a %s", modulo);
        return -1;
    }
    return 0;
}
/*
 * Envia el tipo de modulo que se está conectando.
 *
 * fd: socket ya conectado (devuelto por crear_conexion)
 *
 * codigo: tipo de handshake a enviar.
 *         Valores posibles (definidos en protocolo.h):
 *           - MSG_HANDSHAKE_CPU
 *           - MSG_HANDSHAKE_IO
 *           - MSG_HANDSHAKE_KM
 *           - MSG_HANDSHAKE_KERNEL_SCHEDULER
 *           - MSG_HANDSHAKE_MEMORY_STICK
 *           - MSG_HANDSHAKE_SWAP
 *
 * logger: logger del módulo que llama (para logs)
 *
 * modulo: string descriptivo del destino (ej: "KERNEL MEMORY")
 *         SOLO para logs
 *
 * return:
 *   0  -> OK
 *  -1  -> ERROR
 */

/* ---------------- RECIBE_CONFIRMACION/RECHAZO_DEL_SERVIDOR ---------------- */
int recibir_confirmacion(int fd, t_msg_tipo* respuesta, t_log* logger, char* modulo) {
    if (recv(fd, respuesta, sizeof(t_msg_tipo), MSG_WAITALL) <= 0) {
        log_error(logger, "Error recibiendo confirmacion de %s", modulo);
        return -1;
    }

    if (*respuesta != MSG_OK) {
        log_error(logger, "%s rechazo la conexion", modulo);
        return -1;
    }
    return 0;
}

/*
 * recibir_confirmacion:
 * Espera respuesta del servidor al handshake enviado.
 *
 * fd: socket conectado
 *
 * respuesta: puntero donde se guarda la respuesta recibida
 *  * Valores esperados :
 *   - MSG_OK         -> conexión aceptada
 *   - MSG_RECHAZADO  -> conexión rechazada
 *
 * logger: logger del módulo
 *
 * modulo: nombre del módulo remoto (para logs)
 *
 * return:
 *   0  -> OK
 *  -1  -> ERROR o rechazo
 */

/*------PARA SERVIDOR--------*/

/* ---------------- RECIBE_HANDSHAKE_DEL CLIENTE ---------------- */
int recibir_handshake(int fd, t_msg_tipo* codigo, t_log* logger) {
    if (recv(fd, codigo, sizeof(t_msg_tipo), MSG_WAITALL) <= 0) {
        log_error(logger, "Error recibiendo handshake");
        return -1;
    }
    return 0;
}
/*
 * recibir_handshake:
 * Recibe el tipo de módulo que intenta conectarse.
 *
 * fd: socket del cliente (accept)
 *
 * codigo: puntero donde se guarda el tipo recibido
 *
 * logger: logger del servidor
 *
 * return:
 *   0  -> OK
 *  -1  -> ERROR
 */

/* ---------------- ENVIA_CONFIRMACION/RECHAZO A CLIENTE ---------------- */
int enviar_confirmacion(int fd, t_msg_tipo respuesta, t_log* logger) {
    if (send(fd, &respuesta, sizeof(t_msg_tipo), 0) <= 0) {
        log_error(logger, "Error enviando confirmacion");
        return -1;
    }
    return 0;
}
/*
 * enviar_confirmacion:
 * Responde al cliente si la conexión fue aceptada o no.
 *
 * fd: socket del cliente
 *
 * respuesta:
 *   - MSG_OK         -> aceptar conexión
 *   - MSG_RECHAZADO  -> rechazar conexión
 *
 * logger: logger del servidor
 *
 * return:
 *   0  -> OK
 *  -1  -> ERROR
 */




