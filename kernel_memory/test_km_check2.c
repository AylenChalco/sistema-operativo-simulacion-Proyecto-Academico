#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include "../utils/src/utils/sockets.h"
#include "../utils/src/utils/protocolo.h"

int main() {
    printf("=== TEST KERNEL MEMORY ===\n");

    // 1. Conectarse como Scheduler
    int fd_ks = crear_conexion("127.0.0.1", "8001");
    if (fd_ks < 0) { printf("ERROR: no se pudo conectar al KM\n"); return 1; }

    t_msg_tipo hs = MSG_HANDSHAKE_KERNEL_SCHEDULER;
    send(fd_ks, &hs, sizeof(t_msg_tipo), 0);
    t_msg_tipo respuesta;
    recv(fd_ks, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);
    printf("Handshake Scheduler: %s\n", respuesta == MSG_OK ? "OK" : "ERROR");

    // 2. Crear proceso PID=1 con archivo init.txt
    t_msg_tipo msg = MSG_CREAR_PROCESO;
    send(fd_ks, &msg, sizeof(t_msg_tipo), 0);
    uint32_t pid = 1;
    send(fd_ks, &pid, sizeof(uint32_t), 0);
    char* path = "init.txt";
    uint32_t largo = strlen(path) + 1;
    send(fd_ks, &largo, sizeof(uint32_t), 0);
    send(fd_ks, path, largo, 0);
    recv(fd_ks, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);
    printf("Crear proceso PID=1: %s\n", respuesta == MSG_OK ? "OK" : "ERROR");

    // 3. Conectarse como CPU
    int fd_cpu = crear_conexion("127.0.0.1", "8001");
    hs = MSG_HANDSHAKE_CPU;
    send(fd_cpu, &hs, sizeof(t_msg_tipo), 0);
    recv(fd_cpu, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);
    uint32_t id_cpu = 99;
    send(fd_cpu, &id_cpu, sizeof(uint32_t), 0);

    // 4. Pedir instrucción PC=0 del PID=1
    msg = MSG_FETCH_INSTRUCCION;
    send(fd_cpu, &msg, sizeof(t_msg_tipo), 0);
    send(fd_cpu, &pid, sizeof(uint32_t), 0);
    uint32_t pc = 0;
    send(fd_cpu, &pc, sizeof(uint32_t), 0);

    uint32_t largo_resp;
    recv(fd_cpu, &largo_resp, sizeof(uint32_t), MSG_WAITALL);
    if (largo_resp > 0) {
        char instruccion[256];
        recv(fd_cpu, instruccion, largo_resp, MSG_WAITALL);
        printf("Instruccion PC=0: '%s'\n", instruccion);
    } else {
        printf("ERROR: instruccion no encontrada\n");
    }

    printf("=== FIN TEST ===\n");
    return 0;
}