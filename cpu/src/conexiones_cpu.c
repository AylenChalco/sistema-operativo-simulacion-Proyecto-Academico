#include "conexiones_cpu.h"

#include <utils/sockets.h>
#include <utils/protocolo.h>

#include <sys/socket.h>
#include <unistd.h>


static int conectar_y_handshake_generico(char* ip, char* puerto, t_log* logger, char* nombre_modulo, t_msg_tipo respuesta_esperada) {

    int conexion = crear_conexion(ip, puerto);

    if (conexion < 0) {
        log_error(logger, "Fallo conexion a %s en %s:%s", nombre_modulo, ip, puerto);
        return -1;
    }

    t_msg_tipo hs = MSG_HANDSHAKE_CPU;
    t_msg_tipo respuesta;

    log_info(logger, "Enviando handshake a %s", nombre_modulo);

    if (send(conexion, &hs, sizeof(t_msg_tipo), 0) <= 0) {
        log_error(logger, "Error enviando handshake a %s", nombre_modulo);
        close(conexion);
        return -1;
    }
    
    int bytes = recv(conexion, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);

    if (bytes <= 0) {
        log_error(logger, "Error recibiendo handshake de %s", nombre_modulo);
        close(conexion);
        return -1;
    }

    if (respuesta != respuesta_esperada) {
        log_error(logger,"Handshake invalido con %s. Esperaba %u y recibi %u", nombre_modulo, respuesta_esperada, respuesta);
        close(conexion);
        return -1;
    }

    log_info(logger, "Handshake exitoso con %s", nombre_modulo);

    return conexion;
}

int conectar_y_handshake_scheduler(char* ip, char* puerto, t_log* logger) {
    return conectar_y_handshake_generico(ip, puerto, logger, "Kernel Scheduler", MSG_HANDSHAKE_KERNEL_SCHEDULER);
    }

int conectar_y_handshake_memory(char* ip, char* puerto, t_log* logger) {
    return conectar_y_handshake_generico(ip, puerto, logger, "Kernel Memory", MSG_HANDSHAKE_KM);
    }

int conectar_y_handshake_stick(char* ip, char* puerto, t_log* logger) {
    return conectar_y_handshake_generico(ip, puerto, logger, "Memory Stick", MSG_HANDSHAKE_MEMORY_STICK);
    }