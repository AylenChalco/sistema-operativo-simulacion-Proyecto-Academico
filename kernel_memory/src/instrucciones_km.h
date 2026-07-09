#ifndef INSTRUCCIONES_KM_H
#define INSTRUCCIONES_KM_H

#include "gestor_kernel_memory.h"

// Mapeo un PID a la lista de instrucciones
typedef struct {
    uint32_t pid;
    t_list*  instrucciones;  // lista de char*
    t_registros_cpu registros;
    t_list* tabla_segmentos;
    t_list* segmentos_en_swap;
} t_proceso_km;

typedef struct {
    uint32_t base;
    uint32_t tamanio;
} t_hueco_libre;

// Posibles resultados al intentar crear un segmento.
typedef enum {
    KM_SEGMENTO_CREADO,
    KM_SEGMENTO_REQUIERE_COMPACTACION,
    KM_SEGMENTO_SIN_ESPACIO,
    KM_SEGMENTO_ERROR
} t_resultado_crear_segmento;

//Puntero a una función que mueve un rango de memoria y devuelve si tuvo éxito.
typedef bool (*t_mover_rango_fisico)(
    uint32_t direccion_origen,
    uint32_t direccion_destino,
    uint32_t tamanio
);

// Lista global de procesos
extern t_list*          lista_procesos_km;
extern pthread_mutex_t  mutex_procesos_km;

extern t_list* lista_huecos_libres;
extern pthread_mutex_t mutex_memoria_usuario;

void km_init();
void km_crear_proceso(uint32_t pid, char* path_relativo);
bool km_finalizar_proceso(uint32_t pid);
char* km_get_instruccion(uint32_t pid, uint32_t pc);

bool km_obtener_contexto(uint32_t pid, t_registros_cpu* registros_destino, t_list** tabla_segmentos_destino);
bool km_actualizar_registros(uint32_t pid, const t_registros_cpu* registros_nuevos);

bool km_registrar_memory_stick(int fd_cliente, uint32_t tam_memoria, const char* puerto);
bool km_desregistrar_memory_stick(int fd_cliente);
uint32_t km_memoria_libre(void);

t_resultado_crear_segmento km_crear_segmento(uint32_t pid, uint32_t id_segmento, uint32_t tamanio);
bool km_eliminar_segmento(uint32_t pid, uint32_t id_segmento);
bool km_compactar(t_mover_rango_fisico mover_rango);

bool km_leer_datos(uint32_t pid, uint32_t direccion_logica, uint32_t tamanio, void* destino);
bool km_escribir_datos(uint32_t pid, uint32_t direccion_logica, uint32_t tamanio, const void* contenido);

bool km_leer_fisica(uint32_t direccion_fisica, uint32_t tamanio, void* destino);
bool km_escribir_fisica(uint32_t direccion_fisica, uint32_t tamanio, const void* contenido);
bool km_mover_rango_fisico(uint32_t direccion_origen, uint32_t direccion_destino, uint32_t tamanio);

void km_registrar_swap(int fd, uint32_t block_sz, uint32_t file_sz);

// FD del SWAP (guardado cuando se conecta)
extern int fd_swap;
extern uint32_t swap_block_size;
extern uint32_t swap_file_size;
extern pthread_mutex_t mutex_swap;

// Estructura para trackear en qué bloques de SWAP está cada segmento suspendido
typedef struct {
    uint32_t id_segmento;
    uint32_t bloque_swap;   // número de bloque donde está guardado
    uint32_t tamanio;
} t_segmento_swap;

// Prototipos nuevos
bool km_suspender_proceso(uint32_t pid);
bool km_des_suspender_proceso(uint32_t pid);
#endif