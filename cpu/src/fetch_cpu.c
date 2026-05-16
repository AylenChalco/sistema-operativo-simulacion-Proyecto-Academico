#include "fetch_cpu.h"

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
        switch(tipo_mensaje) {

            case MSG_OK:

                t_contexto_ejecucion contexto;

                //recibe contexto de k scheduler 
                recv(conexion_k_scheduler, &(contexto.pid), sizeof(uint32_t), MSG_WAITALL);

                recv(conexion_k_scheduler, &(contexto.registros), sizeof(t_registros_cpu), MSG_WAITALL);

                int cantidad_segmentos;

                recv(conexion_k_scheduler, &cantidad_segmentos, sizeof(int), MSG_WAITALL);

                contexto.tabla_segmentos = list_create();

                for(int i = 0; i < cantidad_segmentos; i++) {

                    t_segmento* segmento = malloc(sizeof(t_segmento));

                    recv(conexion_k_scheduler, segmento, sizeof(t_segmento), MSG_WAITALL);

                    list_add(contexto.tabla_segmentos, segmento);
                }

                log_info(logger, "PID %d recibido", contexto.pid);

                ejecutar_proceso(&contexto);

                list_destroy_and_destroy_elements(contexto.tabla_segmentos, free);

                break;

            default:

                log_warning(logger,
                            "Mensaje desconocido");

                break;
        }
        
    }
}


void ejecutar_proceso(t_contexto_ejecucion* contexto) {

    bool ejecutando = true; //false en decode

    while(ejecutando) {

        char* instruccion = fetch(contexto);

        if(instruccion == NULL) {
            log_error(logger, "Error en FETCH");
            /*ejecutando = false;
            continue;*/
            break;
        }

        //printf("FETCH: %s\n", instruccion);

        // decode()
        // execute()
        // check_interrupt()

        contexto->registros.REG_PC++;
        free(instruccion);
    }
}

char* fetch(t_contexto_ejecucion* contexto) {

    t_msg_tipo tipo = MSG_FETCH_INSTRUCCION;

    //pide instruccion a K memory del pid .... en el pc ...
    send(conexion_k_memory,&tipo,sizeof(tipo),0);

    send(conexion_k_memory,&(contexto->pid),sizeof(uint32_t),0);

    send(conexion_k_memory,&(contexto->registros.REG_PC),sizeof(uint32_t),0);

    int tamanio_instruccion;

    //recibe instruccion de K memory
    ssize_t bytes_recibidos = recv(conexion_k_memory, &tamanio_instruccion, sizeof(int), MSG_WAITALL);//recibe el tamanioo de instruccion de K memory

    if(bytes_recibidos <= 0) {
        log_error(logger, "Error recibiendo tamaño de instrucción");
        return NULL;
    }

    char* instruccion = malloc(tamanio_instruccion+1);

    bytes_recibidos = recv(conexion_k_memory, instruccion, tamanio_instruccion, MSG_WAITALL);

    if(bytes_recibidos <= 0) {
        log_error(logger, "Error recibiendo instrucción");
        free(instruccion);
        return NULL;
    }

    instruccion[tamanio_instruccion] = '\0';

    log_info(logger,"PID: %d - FETCH - PC: %d",contexto->pid,contexto->registros.REG_PC);

    return instruccion;
}