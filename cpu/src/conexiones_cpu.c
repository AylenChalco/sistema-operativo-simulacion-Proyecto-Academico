#include "conexiones_cpu.h"


static int conectar_y_handshake_generico(char* ip, char* puerto, char* nombre_modulo) {

    //CREA CONEXION
    int conexion = crear_conexion(ip, puerto);

    //VALIDAR CONEXION
    if (conexion < 0) {
        log_error(logger, "Fallo conexion a %s en %s:%s", nombre_modulo, ip, puerto);
        return -1;
    }

    //t_msg_tipo hs = MSG_HANDSHAKE_CPU;

    log_info(logger, "Enviando handshake a %s", nombre_modulo);
    
    //ENVIA HANDSHAKE Y VALIDA ENVIO
    
    if (enviar_handshake(conexion, MSG_HANDSHAKE_CPU, logger, nombre_modulo) < 0) {
        //close(conexion);
        return -1;
    }
    
    //EL MODULO RECEPTOR CONFIRMA QUE LE LLEGO EL HANDSHAKE
    t_msg_tipo respuesta;

    if (recibir_confirmacion(conexion, &respuesta, logger, nombre_modulo) < 0) {
        //close(fd);
        return -1;
    }   

    log_info(logger, "## Conexion establecida con %s", nombre_modulo);

    return conexion;

}
//KERNEL SCHEDULER
int conectar_y_handshake_scheduler(char* ip, char* puerto) {
    return conectar_y_handshake_generico(ip, puerto, "KERNEL SCHEDULER");
    }
//KERNEL MEMORY
int conectar_y_handshake_memory(char* ip, char* puerto) {
    return conectar_y_handshake_generico(ip, puerto, "KERNEL MEMORY");
    }
//MEMORY STICK
int conectar_y_handshake_stick(char* ip, char* puerto) {
    return conectar_y_handshake_generico(ip, puerto, "MEMORY STICK");
    }

//Cierra conexiones
void cerrar_conexiones(){
    if (conexion_k_scheduler != -1) {
        close(conexion_k_scheduler);
        log_info(logger, "Conexion Kernel Scheduler cerrada");
    }

    if (conexion_k_memory != -1) {
        close(conexion_k_memory);
        log_info(logger, "Conexion Kernel Memory cerrada");
    }

    if (conexion_m_stick != -1) {
        close(conexion_m_stick);
        log_info(logger, "Conexion Memory Stick cerrada");
    }

} 