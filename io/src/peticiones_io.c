#include "peticiones_io.h"

void esperar_peticiones(void) {
    t_msg_tipo tipo_mensaje;

    
    while (1) {
        ssize_t bytes_recibidos = recv(fd_kernel_scheduler, &tipo_mensaje, sizeof(t_msg_tipo), MSG_WAITALL);

        if (bytes_recibidos == 0) { // El kernel cerró la conexión
            log_warning(logger, "Kernel Scheduler cerro la conexion");
            break;
        }

        if (bytes_recibidos < 0) { // Ocurrió un error al recibir datos
            log_error(logger, "Error recibiendo peticiones del Kernel Scheduler");
            break;
        }

        log_info(logger, "Mensaje recibido desde Kernel Scheduler. Tipo: %u", tipo_mensaje);
    }
}