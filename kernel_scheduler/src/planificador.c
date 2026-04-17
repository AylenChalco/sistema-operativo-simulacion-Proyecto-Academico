// kernel_scheduler/src/planificador.c
#include "planificador.h"
#include <stdlib.h>
#include <commons/log.h>

extern t_log* logger;

// --- Definición de colas ---
t_queue* cola_new;
t_queue* cola_ready;
t_list*  colas_multinivel;
t_list*  lista_block;
t_list*  lista_susp_block;
t_list*  lista_susp_ready;
t_list*  lista_exec;

// --- Mutexes ---
pthread_mutex_t mutex_new        = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_ready      = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_block      = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_susp_block = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_susp_ready = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_exec       = PTHREAD_MUTEX_INITIALIZER;

// --- Semáforo para despertar planificador ---
pthread_cond_t  cond_ready       = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex_cond_ready = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t  cond_new         = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex_cond_new   = PTHREAD_MUTEX_INITIALIZER;

// --- Compactación ---
bool compactando = false;
pthread_mutex_t mutex_compactacion = PTHREAD_MUTEX_INITIALIZER;

// SUSPENSION TIME
int suspension_timeout;

// --- Semáforo para despertar la memoria ---
pthread_cond_t  cond_memoria       = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex_cond_memoria = PTHREAD_MUTEX_INITIALIZER;

// algoritmo activo
static t_algoritmo algoritmo_activo;
static int         quantum_ms;

// estado a string
char* estado_to_string(t_estado estado) {
    switch (estado) {
        case NEW:        return "NEW";
        case READY:      return "READY";
        case EXEC:       return "EXEC";
        case BLOCK:      return "BLOCK";
        case SUSP_BLOCK: return "SUSP_BLOCK";
        case SUSP_READY: return "SUSP_READY";
        case EXIT_STATE: return "EXIT";
        default:         return "DESCONOCIDO";
    }
}

void iniciar_compactacion() {
    log_info(logger, "## Inicio de compactacion");

    pthread_mutex_lock(&mutex_compactacion);
    compactando = true;
    pthread_mutex_unlock(&mutex_compactacion);

    // desalojar todos los procesos en EXEC
    pthread_mutex_lock(&mutex_exec);
    t_list_iterator* lista_exec_iterator = list_iterator_create(lista_exec);
    while (list_iterator_has_next(lista_exec_iterator)) {
        t_proceso* proceso = list_iterator_next(lista_exec_iterator);
        list_iterator_remove(lista_exec_iterator);

        // Los paso a READY
        proceso_transicion(proceso, READY);

        pthread_mutex_lock(&mutex_ready);
        if (algoritmo_activo == CMN) {
            t_queue* cola = list_get(colas_multinivel, proceso->prioridad);
            list_add_in_index(cola->elements, 0, proceso);
        } else {
            list_add_in_index(cola_ready->elements, 0, proceso);
        }
        pthread_mutex_unlock(&mutex_ready);
    }
    list_iterator_destroy(lista_exec_iterator);
    pthread_mutex_unlock(&mutex_exec);
}


void fin_compactacion() {
    log_info(logger, "## Fin de compactacion");

    pthread_mutex_lock(&mutex_compactacion);
    compactando = false;
    pthread_mutex_unlock(&mutex_compactacion);

    pthread_mutex_lock(&mutex_cond_ready);
    pthread_cond_signal(&cond_ready);
    pthread_mutex_unlock(&mutex_cond_ready);
}

void planificador_init(t_algoritmo algoritmo, int quantum, int num_colas, char** algoritmos_colas) {
    algoritmo_activo = algoritmo;

    if (algoritmo == RR || algoritmo == CMN) {
        quantum_ms = quantum;
    } else {
        quantum_ms = -1; // FIFO
    }

    cola_new         = queue_create();
    cola_ready       = queue_create();
    lista_block      = list_create();
    lista_susp_block = list_create();
    lista_susp_ready = list_create();
    lista_exec       = list_create();

    if (algoritmo == CMN) {
        colas_multinivel = list_create();
        for (int i = 0; i < num_colas; i++) {
            list_add(colas_multinivel, queue_create());
        }
    }

    log_info(logger, "## Planificador inicializado - Algoritmo: %s",
             algoritmo == FIFO ? "FIFO" : algoritmo == RR ? "RR" : "CMN");
}

void proceso_transicion(t_proceso* proceso, t_estado nuevo_estado) {
    log_info(logger, "## (%d) Pasa del estado %s al estado %s",
         proceso->pid,
         estado_to_string(proceso->estado),
         estado_to_string(nuevo_estado));
    proceso->estado = nuevo_estado;
}

void* hilo_largo_plazo(void* arg) {
    while (1) {
        // esperar a que haya algo en NEW
        pthread_mutex_lock(&mutex_cond_new);
        while (queue_is_empty(cola_new)) {
            pthread_cond_wait(&cond_new, &mutex_cond_new);
        }
        pthread_mutex_unlock(&mutex_cond_new);

        pthread_mutex_lock(&mutex_new);
        t_proceso* proceso = queue_pop(cola_new);
        pthread_mutex_unlock(&mutex_new);

        if (proceso == NULL) continue;

        proceso_transicion(proceso, READY);
        log_info(logger, "## (%d) Se crea el proceso - Estado: NEW", proceso->pid);

        if (algoritmo_activo == CMN) {
            // agregar a la cola de su prioridad
            pthread_mutex_lock(&mutex_ready);
            t_queue* cola = list_get(colas_multinivel, proceso->prioridad);
            queue_push(cola, proceso);
            pthread_mutex_unlock(&mutex_ready);
        } else {
            // FIFO o RR — una sola cola
            pthread_mutex_lock(&mutex_ready);
            queue_push(cola_ready, proceso);
            pthread_mutex_unlock(&mutex_ready);
        }

        // despertar al planificador de corto plazo
        pthread_mutex_lock(&mutex_cond_ready);
        pthread_cond_signal(&cond_ready);
        pthread_mutex_unlock(&mutex_cond_ready);
    }
    return NULL;
}

void* hilo_corto_plazo(void* arg) {
    while (1) {
        // esperar a que haya algo en READY
        pthread_mutex_lock(&mutex_cond_ready);
        while (1) {
            pthread_mutex_lock(&mutex_compactacion);
            bool esta_compactando = compactando;
            pthread_mutex_unlock(&mutex_compactacion);
            if (esta_compactando) {
                pthread_cond_wait(&cond_ready, &mutex_cond_ready);
                continue;
            }

            if (algoritmo_activo == CMN) {
                // verificar si alguna cola multinivel tiene algo
                bool hay_proceso = false;
                for (int i = 0; i < list_size(colas_multinivel); i++) {
                    t_queue* cola = list_get(colas_multinivel, i);
                    if (!queue_is_empty(cola)) {
                        hay_proceso = true;
                        break;
                    }
                }
                if (hay_proceso) break;
            } else {
                if (!queue_is_empty(cola_ready)) break;
            }
            pthread_cond_wait(&cond_ready, &mutex_cond_ready);
        }
        pthread_mutex_unlock(&mutex_cond_ready);

        // sacar proceso de READY según algoritmo
        t_proceso* proceso = NULL;

        pthread_mutex_lock(&mutex_ready);
        if (algoritmo_activo == CMN) {
            // recorrer colas de mayor a menor prioridad
            for (int i = 0; i < list_size(colas_multinivel); i++) {         // hasta que no esté hecho CPU a checkear
                t_queue* cola = list_get(colas_multinivel, i);
                if (!queue_is_empty(cola)) {
                    proceso = queue_pop(cola);
                    break;
                }
            }
        } else {
            // FIFO y RR — una sola cola
            proceso = queue_pop(cola_ready);
        }
        pthread_mutex_unlock(&mutex_ready);

        if (proceso == NULL) continue;

        // mandar proceso a una CPU libre
        proceso_transicion(proceso, EXEC);

        // buscar CPU libre y mandarle el proceso
        // send(fd_cpu, &proceso->pid, sizeof(uint32_t), 0);  // por lo que entendi el ks le manda el pid ya que es el que decide
                                                              // quien ejecuta y el km el contexto de ejecucion en base al pid dado. 
    }
    return NULL;
}

void* hilo_mediano_plazo(void* arg) {
    while (1) {
        // esperar señal de KM de que hay memoria disponible
        pthread_mutex_lock(&mutex_cond_memoria);
        pthread_cond_wait(&cond_memoria, &mutex_cond_memoria);
        pthread_mutex_unlock(&mutex_cond_memoria);

        // recorrer susp_ready por prioridad y des suspender (cuando esté KM)
    }
    return NULL;
}

void* hilo_timer_suspension(void* arg) {
    t_proceso* proceso = (t_proceso*) arg;
    
    usleep(suspension_timeout * 1000);
    
    pthread_mutex_lock(&mutex_block);
    if (proceso->estado == BLOCK) {
        proceso_transicion(proceso, SUSP_BLOCK);
        // TODO: avisar a KM que mueva segmentos a SWAP
    }
    pthread_mutex_unlock(&mutex_block);
    
    return NULL;
}

void bloquear_proceso(t_proceso* proceso) {
    proceso_transicion(proceso, BLOCK);
    
    pthread_t hilo;
    pthread_create(&hilo, NULL, hilo_timer_suspension, proceso);
    pthread_detach(hilo);
}