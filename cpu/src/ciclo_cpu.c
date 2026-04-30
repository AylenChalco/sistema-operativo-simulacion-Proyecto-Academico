#include "ciclo_cpu.h"



void ejecutar_ciclo_cpu() {
    while (1) {

        //Variables necesarias
        //
        t_msg_tipo tipo_mensaje;

        ssize_t bytes_recibidos = recv(conexion_k_scheduler, &tipo_mensaje, sizeof(tipo_mensaje), MSG_WAITALL);

        if (bytes_recibidos == 0) {
            log_warning(logger, "Kernel Scheduler desconectado");
            break;
        }

        //ejecutar_mas_procesos
    }
}
/*
void pedir_instruccion(int pid, int pc){
}

*/