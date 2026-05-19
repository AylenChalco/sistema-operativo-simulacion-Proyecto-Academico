//fifo, rr y colas multinivel
#ifndef PLANIFICADOR_H
#define PLANIFICADOR_H

#include "gestor_ks.h"

// --- Estado del proceso ---
typedef enum {
    NEW,
    READY,
    EXEC,
    BLOCK,
    SUSP_BLOCK,
    SUSP_READY,
    EXIT_STATE
} t_estado;

// --- Algoritmo de planificación ---
typedef enum {
    FIFO,
    RR,
    CMN
} t_algoritmo;

// --- Proceso ---
typedef struct {
    uint32_t  pid;
    uint32_t  prioridad;
    t_estado  estado;
    int       fd_cpu;        // fd de la CPU que lo está ejecutando (-1 si no ejecuta)
    long      tiempo_bloqueo; // timestamp de cuando entró a BLOCK (para mediano plazo)
    char*     path;
} t_proceso;

// --- Compactación ---
extern bool compactando;
extern pthread_mutex_t mutex_compactacion;

// --- Colas por estado ---
extern t_queue* cola_new;
extern t_queue* cola_ready;       // para FIFO y RR
extern t_list*  colas_multinivel; // para CMN, lista de t_queue*
extern t_list*  lista_block;
extern t_list*  lista_susp_block;
extern t_list*  lista_susp_ready;
extern t_list*  lista_exec;

// --- Mutexes ---
extern pthread_mutex_t mutex_new;
extern pthread_mutex_t mutex_ready;
extern pthread_mutex_t mutex_block;
extern pthread_mutex_t mutex_susp_block;
extern pthread_mutex_t mutex_susp_ready;
extern pthread_mutex_t mutex_exec;

// --- Semáforo para despertar al planificador de corto plazo ---
extern pthread_cond_t  cond_ready;
extern pthread_mutex_t mutex_cond_ready;

// --- Semáforo para despertar al planificador de corto plazo ---
extern pthread_cond_t  cond_new;
extern pthread_mutex_t mutex_cond_new;

// --- Semáforo para despertar a la memoria ---
extern pthread_cond_t  cond_memoria;
extern pthread_mutex_t mutex_cond_memoria;

// --- SUSPENSION TIME
extern int suspension_timeout;

// --- Funciones ---
void planificador_init(t_algoritmo algoritmo, int quantum, int num_colas, char** algoritmos_colas);
void proceso_transicion(t_proceso* proceso, t_estado nuevo_estado);
void* hilo_largo_plazo(void* arg);
void* hilo_corto_plazo(void* arg);
void* hilo_mediano_plazo(void* arg);
char* estado_to_string(t_estado estado);
void bloquear_proceso(t_proceso* proceso);
void desbloquear_proceso(t_proceso* proceso);
void* hilo_timer_suspension(void* arg);
void fin_compactacion();
void iniciar_compactacion();
t_proceso* proceso_crear(uint32_t prioridad, char *path);
t_proceso* buscar_proceso_por_pid(uint32_t pid);
void finalizar_proceso(uint32_t pid, char* motivo);
void* hilo_timer_quantum(void* arg);
void finalizar_todos_los_procesos();
t_algoritmo obtener_algoritmo();


#endif