#include "conexiones_io.h"

int conectar_a_kernel_scheduler(void){

  fd_kernel_scheduler = crear_conexion(ip_kernel_scheduler, puerto_kernel_scheduler);

    if (fd_kernel_scheduler < 0) {
        log_error(logger, "No se pudo conectar a Kernel Scheduler");
        return -1;
    }

    t_msg_tipo handshake = MSG_HANDSHAKE_IO; //Handshake que envia IO.
    if (enviar_handshake(fd_kernel_scheduler, handshake, logger, "KERNEL SCHEDULER") < 0) {
        log_error(logger, "No se pudo enviar el handshake al Kernel Scheduler");
        close(fd_kernel_scheduler);
        fd_kernel_scheduler = -1;
        return -1;
    }

    //Respuesta de Kernel Scheduler
    t_msg_tipo respuesta;
    if (recibir_confirmacion(fd_kernel_scheduler, &respuesta, logger, "KERNEL SCHEDULER") < 0) {
        close(fd_kernel_scheduler);
        fd_kernel_scheduler = -1;
        return -1;
    }

    if (send(fd_kernel_scheduler, &io_tipo, sizeof(t_io_tipo), 0) <= 0) {
        log_error(logger, "No se pudo enviar el tipo de IO al Kernel Scheduler");
        close(fd_kernel_scheduler);
        fd_kernel_scheduler = -1;
        return -1;
    }

    return 0;
}