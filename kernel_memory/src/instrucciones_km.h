#ifndef INSTRUCCIONES_KM_H
#define INSTRUCCIONES_KM_H

#include "gestor_kernel_memory.h"

// Mapeo un PID a la lista de instrucciones
typedef struct {
    uint32_t pid;
    t_list*  instrucciones;  // lista de char*
    t_registros_cpu registros;
    t_list* tabla_segmentos;
} t_proceso_km;

typedef struct {
    uint32_t base;
    uint32_t tamanio;
} t_hueco_libre;

// Lista global de procesos
extern t_list*          lista_procesos_km;
extern pthread_mutex_t  mutex_procesos_km;

extern t_list* lista_huecos_libres;
extern pthread_mutex_t mutex_memoria_usuario;

void km_init();
void km_crear_proceso(uint32_t pid, char* path_relativo);
char* km_get_instruccion(uint32_t pid, uint32_t pc);

void km_agregar_memoria(uint32_t tamanio);
uint32_t km_memoria_libre(void);

bool km_crear_segmento(uint32_t pid, uint32_t id_segmento, uint32_t tamanio);
bool km_eliminar_segmento(uint32_t pid, uint32_t id_segmento);

#endif