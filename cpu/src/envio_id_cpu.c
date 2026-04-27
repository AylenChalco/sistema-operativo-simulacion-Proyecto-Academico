#include "envio_id_cpu.h"

void enviar_id(uint32_t id){
    if (send(conexion_m_stick, &id, sizeof(id), 0) <= 0) {
        log_error(logger, "Error de Envio de ID %d a STICK ", id );
        exit(EXIT_FAILURE);
    }

    log_info(logger, "Se envio ID a Stick");
}