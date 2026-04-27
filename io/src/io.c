#include "io.h"

int main(int argc, char* argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Uso: %s [Archivo Config] [Tipo]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (iniciar_io(argv[1], argv[2]) != 0) {
        finalizar_io();
        return EXIT_FAILURE;
    }

    esperar_peticiones();
    finalizar_io();
    return EXIT_SUCCESS;
}
