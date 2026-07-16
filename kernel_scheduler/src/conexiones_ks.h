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
    bool interrupcion_pendiente;
    bool desalojo_compactacion_pendiente;
    bool desalojo_prioridad_pendiente; 
    bool esperando_respuesta_memoria;
    pthread_mutex_t mutex_envio;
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
bool enviar_mensaje_cpu(int fd_cpu, t_msg_tipo mensaje, const void* payload, size_t payload_size);
bool enviar_mensaje_cpu_bajo_mutex_cpus(t_cpu_conectada* cpu, t_msg_tipo mensaje, const void* payload, size_t payload_size);
void* atender_km(void* arg);
#endif