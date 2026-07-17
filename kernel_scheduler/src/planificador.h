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

// --- Tipo de IO pendiente ---
typedef enum {
    IO_PENDIENTE_NINGUNA,
    IO_PENDIENTE_STDIN,
    IO_PENDIENTE_STDOUT
} t_tipo_io_pendiente;

// --- Proceso ---
typedef struct {
    uint32_t  pid;
    uint32_t  prioridad;
    uint32_t  prioridad_original; //por si hay herencia
    uint64_t generacion_ejecucion;
    uint64_t generacion_bloqueo;
    t_estado  estado;
    int       fd_cpu;        // fd de la CPU que lo está ejecutando (-1 si no ejecuta)
    long      tiempo_bloqueo; // timestamp de cuando entró a BLOCK (para mediano plazo)
    char*     path;
    t_tipo_io_pendiente io_pendiente;
    uint32_t direccion_io;
    uint32_t tamanio_io;
    void* contenido_stdin_pendiente; // Datos devueltos por STDIN que todavía no pudieron escribirse porque el proceso estaba suspendido
    uint32_t tamanio_stdin_pendiente;
    bool desuspension_en_curso; // Evita solicitar varias veces la des-suspensión del mismo proceso
    // MEM_ALLOC que debe reintentarse cuando Kernel Memory libere espacio
    bool mem_alloc_pendiente;
    bool mem_alloc_solicitud_en_curso;
    uint32_t mem_alloc_id_segmento;
    uint32_t mem_alloc_tamanio;
    int fd_cpu_memoria;
    bool mem_alloc_listo_para_reanudar;
} t_proceso;

// --- Compactación ---
extern bool compactando;
extern pthread_mutex_t mutex_compactacion;
extern int desalojos_compactacion_pendientes;
extern pthread_mutex_t mutex_desalojos_compactacion;
extern pthread_cond_t cond_desalojos_compactacion;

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
extern bool evento_memoria_pendiente;

// --- SUSPENSION TIME
extern int suspension_timeout;

extern bool queue_preemption;
// --- Funciones ---
void planificador_init(t_algoritmo algoritmo, int quantum, int num_colas, char** algoritmos_colas);
void proceso_transicion(t_proceso* proceso, t_estado nuevo_estado);
void* hilo_largo_plazo(void* arg);
void* hilo_corto_plazo(void* arg);
void* hilo_mediano_plazo(void* arg);
bool cola_usa_quantum(uint32_t prioridad);
char* estado_to_string(t_estado estado);
void bloquear_proceso(t_proceso* proceso);
void desbloquear_proceso(t_proceso* proceso);
void* hilo_timer_suspension(void* arg);
void fin_compactacion();
void iniciar_compactacion();
t_proceso* proceso_crear(uint32_t prioridad, char *path);
t_proceso* buscar_proceso_por_pid(uint32_t pid);
bool hay_mem_alloc_pendiente(void);
void finalizar_proceso(uint32_t pid, char* motivo);
void* hilo_timer_quantum(void* arg);
void finalizar_todos_los_procesos();
t_algoritmo obtener_algoritmo();
void bloquear_proceso_por_memoria(t_proceso* proceso);
bool reanudar_proceso_en_misma_cpu(t_proceso* proceso);
void intentar_desalojo_por_prioridad(t_proceso* recien_llegado);
void cambiar_prioridad(t_proceso* proceso, uint32_t nueva_prioridad);
void reencolar_proceso_despues_de_syscall(t_proceso* proceso);
bool mas_prioritario_primero(void* a, void* b);
void des_suspender_a_ready(uint32_t pid);
void continuar_en_misma_cpu(t_proceso* proceso); //cambiar el reencolar.
void limpiar_interrupcion_pendiente_cpu(int fd_cpu);

#endif