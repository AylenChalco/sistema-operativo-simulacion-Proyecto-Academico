#include "operaciones_io.h"

int manejar_sleep(uint32_t pid, uint32_t tiempo_ms) {
    log_info(logger, "## PID: %u - Inicio de IO", pid);
    log_info(logger, "## PID: %u - Haciendo sleep por %u milisegundos.", pid, tiempo_ms);

    usleep(tiempo_ms * 1000); //*1000 porque usleep recibe en microsegundo

    log_info(logger, "## PID: %u - Fin de IO", pid);

    return 0;
}


int manejar_stdin(uint32_t pid, uint32_t cantidad, char** buffer_leido) {
    char* entrada = NULL;
    size_t tamanio_buffer = 0;
    ssize_t caracteres_leidos;

    char* buffer_final = malloc(cantidad);

    if (buffer_final == NULL) {
        log_error(logger, "No se pudo reservar memoria para STDIN");
        return -1;
    }

    log_info(logger, "## PID: %u - Inicio de IO", pid);
    log_info(logger, "## PID: %u - Ingrese %u caracteres:", pid, cantidad);

    caracteres_leidos = getline(&entrada, &tamanio_buffer, stdin);

    if (caracteres_leidos < 0) {
        log_error(logger, "No se pudo leer la entrada por teclado");
        free(buffer_final);
        free(entrada);
        return -1;
    }

    if (caracteres_leidos > 0 && entrada[caracteres_leidos - 1] == '\n') { //Elimina el salto de linea del getline()
        entrada[caracteres_leidos - 1] = '\0';
        caracteres_leidos--;
    }

    memset(buffer_final, '\0', cantidad);

    if ((uint32_t) caracteres_leidos >= cantidad) { //copia y trunca
        memcpy(buffer_final, entrada, cantidad);
    } else { //copia
        memcpy(buffer_final, entrada, caracteres_leidos);
    }

    free(entrada);

    *buffer_leido = buffer_final;

    log_info(logger, "## PID: %u - Fin de IO", pid);

    return 0;
}


int manejar_stdout(uint32_t pid, char* contenido, uint32_t tamanio) {
    log_info(logger, "## PID: %u - Inicio de IO", pid);

    printf("%.*s\n", tamanio, contenido);
    log_info(logger, "## PID: %u - %.*s", pid, tamanio, contenido);

    log_info(logger, "## PID: %u - Fin de IO", pid);

    return 0;
}