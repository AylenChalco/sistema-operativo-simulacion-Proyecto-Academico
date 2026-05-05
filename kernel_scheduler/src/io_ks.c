#include "io_ks.h"

static int enviar_todo(int fd, void* datos, size_t tamanio) { //Envía todo en una sola llamada
    size_t enviados = 0;
    char* buffer = datos;

    while (enviados < tamanio) {
        ssize_t bytes = send(fd, buffer + enviados, tamanio - enviados, 0);

        if (bytes <= 0) {
            return -1;
        }

        enviados += bytes;
    }

    return 0;
}

static int recibir_todo(int fd, void* destino, size_t tamanio) { //Recibe todo en una sola llamada
    size_t recibidos = 0;
    char* buffer = destino;

    while (recibidos < tamanio) {
        ssize_t bytes = recv(fd, buffer + recibidos, tamanio - recibidos, MSG_WAITALL);

        if (bytes <= 0) {
            return -1;
        }

        recibidos += bytes;
    }

    return 0;
}

static int enviar_uint32(int fd, uint32_t valor) {
    return enviar_todo(fd, &valor, sizeof(uint32_t));
}

static int recibir_uint32(int fd, uint32_t* valor) {
    return recibir_todo(fd, valor, sizeof(uint32_t));
}

static int enviar_codigo(int fd, t_msg_tipo codigo) {
    return enviar_todo(fd, &codigo, sizeof(t_msg_tipo));
}

static int obtener_fd_io(t_io_tipo tipo_buscado) {
    int fd_encontrado = -1;

    pthread_mutex_lock(&mutex_ios);

    for (int i = 0; i < list_size(ios_conectadas); i++) {
        t_io_conectada* io = list_get(ios_conectadas, i);

        if (io->tipo == tipo_buscado) {
            fd_encontrado = io->fd;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_ios);

    return fd_encontrado;
}

static int esperar_fin_io(int fd_io, uint32_t pid_esperado) {
    t_msg_tipo mensaje;
    uint32_t pid_recibido;

    if (recibir_todo(fd_io, &mensaje, sizeof(t_msg_tipo)) < 0) {
        log_error(logger, "No se pudo recibir el mensaje de fin de IO");
        return -1;
    }

    if (mensaje != MSG_IO_FIN) {
        log_error(logger, "Mensaje inesperado desde IO. Esperaba MSG_IO_FIN y recibi %u", mensaje);
        return -1;
    }

    if (recibir_uint32(fd_io, &pid_recibido) < 0) {
        log_error(logger, "No se pudo recibir el PID de fin de IO");
        return -1;
    }

    if (pid_recibido != pid_esperado) {
        log_warning(logger, "Fin de IO recibido para PID %u, pero se esperaba PID %u",
                    pid_recibido, pid_esperado);
    }

    return 0;
}

int enviar_sleep_a_io(uint32_t pid, uint32_t tiempo_ms) {
    int fd_io = obtener_fd_io(IO_SLEEP);

    if (fd_io < 0) {
        log_error(logger, "No hay IO de tipo SLEEP conectada");
        return -1;
    }

    if (enviar_codigo(fd_io, MSG_IO_SLEEP) < 0 ||
        enviar_uint32(fd_io, pid) < 0 ||
        enviar_uint32(fd_io, tiempo_ms) < 0) {
        log_error(logger, "No se pudo enviar la peticion SLEEP a IO");
        return -1;
    }

    return esperar_fin_io(fd_io, pid);
}

int enviar_stdout_a_io(uint32_t pid, char* contenido, uint32_t tamanio) {
    int fd_io = obtener_fd_io(IO_STDOUT);

    if (fd_io < 0) {
        log_error(logger, "No hay IO de tipo STDOUT conectada");
        return -1;
    }

    if (enviar_codigo(fd_io, MSG_IO_STDOUT) < 0 ||
        enviar_uint32(fd_io, pid) < 0 ||
        enviar_uint32(fd_io, tamanio) < 0 ||
        enviar_todo(fd_io, contenido, tamanio) < 0) {
        log_error(logger, "No se pudo enviar la peticion STDOUT a IO");
        return -1;
    }

    return esperar_fin_io(fd_io, pid);
}

int enviar_stdin_a_io(uint32_t pid, uint32_t cantidad, char** buffer_leido) {
    int fd_io = obtener_fd_io(IO_STDIN);

    if (fd_io < 0) {
        log_error(logger, "No hay IO de tipo STDIN conectada");
        return -1;
    }

    char* buffer = malloc(cantidad);

    if (buffer == NULL) {
        log_error(logger, "No se pudo reservar memoria para recibir STDIN");
        return -1;
    }

    if (enviar_codigo(fd_io, MSG_IO_STDIN) < 0 ||
        enviar_uint32(fd_io, pid) < 0 ||
        enviar_uint32(fd_io, cantidad) < 0) {
        log_error(logger, "No se pudo enviar la peticion STDIN a IO");
        free(buffer);
        return -1;
    }

    if (recibir_todo(fd_io, buffer, cantidad) < 0) {
        log_error(logger, "No se pudo recibir el contenido de STDIN desde IO");
        free(buffer);
        return -1;
    }

    if (esperar_fin_io(fd_io, pid) < 0) {
        free(buffer);
        return -1;
    }

    *buffer_leido = buffer;

    return 0;
}