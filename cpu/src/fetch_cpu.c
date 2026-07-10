#include "fetch_cpu.h"

char* fetch(t_contexto_ejecucion* contexto) {

    t_msg_tipo tipo = MSG_FETCH_INSTRUCCION;

    //log_info(logger, "Solicito la siguiente instruccion..");

    //pide instruccion a K memory del pid .... en el pc ...
    t_paquete* paquete = paquete_create(tipo);

    buffer_add_uint32(paquete->buffer, contexto->pid);
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_PC);

    paquete_enviar(paquete, conexion_k_memory);

    paquete_destroy(paquete);

    //log_info(logger, "Espero la siguiente instruccion..");

    int tamanio_instruccion;

    //recibe instruccion de K memory. Quizas habria que serializarlo
    ssize_t bytes_recibidos = recv(conexion_k_memory, &tamanio_instruccion, sizeof(int), MSG_WAITALL);//recibe el tamanioo de instruccion de K memory

    if(bytes_recibidos <= 0) {
        log_error(logger, "Error recibiendo tamaño de instrucción");
        return NULL;
    }

    //log_info(logger, "Tamaño:  %d", tamanio_instruccion);

    if(tamanio_instruccion==0){
      log_error(logger, "## No se encontro instruccion %d en Memory", contexto->registros.REG_PC);
       return NULL;
    }

    char* instruccion = malloc(tamanio_instruccion + 1);

    if(instruccion == NULL) {
        log_error(logger, "Error reservando memoria");
        return NULL;
    }

    bytes_recibidos = recv(conexion_k_memory, instruccion, tamanio_instruccion, MSG_WAITALL);

    if(bytes_recibidos <= 0) {
        log_error(logger, "Error recibiendo instrucción");
        free(instruccion);
        return NULL;
    }

    instruccion[tamanio_instruccion] = '\0';

    //log_info(logger,"## PID: %d - FETCH - PC: %d",contexto->pid,contexto->registros.REG_PC);

    return instruccion;
}