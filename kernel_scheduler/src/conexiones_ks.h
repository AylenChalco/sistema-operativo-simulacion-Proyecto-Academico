#ifndef CONEXIONES_KS_H
#define CONEXIONES_KS_H

#include "gestor_ks.h"

typedef struct {
    int fd;
    t_io_tipo tipo;
} t_io_conectada;

typedef struct {
    int       fd;
    uint32_t  id;
    bool      ocupada;
    bool interrupcion_pendiente; //Flag: ya se envió una interrupción a esta CPU (para que no se le envie otra)
    bool desalojo_compactacion_pendiente; //Flag: el proceso ejecutado por esta CPU es desalojado especificamente debido a una compactación (para que el scheduler lo ponga al principio de READY)
    bool esperando_respuesta_memoria;//Flag: La CPU está reservada esperando una respuesta de Kernel Memory (Aunque la CPU no esté ejecutando instrucciones en ese momento, no puede recibir otro proceso porque debe continuar con el mismo PID)
} t_cpu_conectada;

extern pthread_cond_t  cond_cpu_libre;
extern pthread_mutex_t mutex_cond_cpu_libre;
extern pthread_mutex_t mutex_cpus;

extern t_list* cpus_conectadas;
extern t_list* ios_conectadas;
extern pthread_mutex_t mutex_ios;

void  conexiones_init();
void* atender_conexion(void* arg);
void  conexiones_destroy();
t_cpu_conectada* buscar_cpu_libre();
void liberar_cpu(int fd_cpu);
void atender_cpu(int fd_cliente, uint32_t id_cpu);
void* atender_km(void* arg);
#endif