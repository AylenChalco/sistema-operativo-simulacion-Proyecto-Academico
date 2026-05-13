#include "comunicaciones_cpu.h"

void enviar_id(uint32_t id, int socket, char* nombre_modulo){
    if (send(socket, &id, sizeof(id), 0) <= 0) {
        log_error(logger, "Error de Envio de ID %d a %s ", id, nombre_modulo );
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Envio exitoso de ID a %s", nombre_modulo);
}