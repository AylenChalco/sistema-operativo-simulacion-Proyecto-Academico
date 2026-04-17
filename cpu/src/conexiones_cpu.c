#include "conexiones_cpu.h"

#include <utils/sockets.h>
#include <utils/protocolo.h>

#include <sys/socket.h>
#include <unistd.h>


static int conectar_y_handshake_generico(char* ip, char* puerto, t_log* logger, char* nombre_modulo) {

    int conexion = crear_conexion(ip, puerto);

    if (conexion < 0) {
        log_error(logger, "Fallo conexion a %s en %s:%s", nombre_modulo, ip, puerto);
        return -1;
    }

    log_info(logger, "Conectado a %s correctamente", nombre_modulo);

    t_msg_tipo hs = MSG_HANDSHAKE_CPU;
    t_msg_tipo respuesta;

    log_info(logger, "Enviando handshake a %s", nombre_modulo);

    if (send(conexion, &hs, sizeof(t_msg_tipo), 0) <= 0) {
        log_error(logger, "Error enviando handshake a %s", nombre_modulo);
        close(conexion);
        return -1;
    }

    log_info(logger, "Handshake enviado correctamente, esperando respuesta...");
/*
    
    int bytes = recv(conexion, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);

    if (bytes <= 0) {
        log_error(logger, "Error recibiendo handshake de %s", nombre_modulo);
        close(conexion);
        return -1;
    }

    log_info(logger, "Respuesta de handshake de %s: %d", nombre_modulo, respuesta);


    if (respuesta != MSG_HANDSHAKE_OK) {
        log_error(logger, "Handshake rechazado por %s", nombre_modulo);
        close(conexion);
        return -1;
    }

    log_info(logger, "Handshake exitoso con %s", nombre_modulo);
*/
    return conexion;
}

int conectar_y_handshake_scheduler(char* ip, char* puerto, t_log* logger) {
    return conectar_y_handshake_generico(ip, puerto, logger, "Kernel Scheduler");
    }

int conectar_y_handshake_memory(char* ip, char* puerto, t_log* logger) {
    return conectar_y_handshake_generico(ip, puerto, logger, "Kernel Memory");
    }

int conectar_y_handshake_stick(char* ip, char* puerto, t_log* logger) {
    return conectar_y_handshake_generico(ip, puerto, logger, "Memory Stick");
    }