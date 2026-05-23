// kernel_scheduler/src/planificador.c
#include "planificador.h"
#include "mutex.h"
#include "conexiones_ks.h"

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

// Contador para asignar PID
static uint32_t proximo_pid = 0;
static pthread_mutex_t mutex_pid = PTHREAD_MUTEX_INITIALIZER;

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

        // Esperar a que haya algo en READY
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
                bool hay_proceso = false;
                for (int i = 0; i < list_size(colas_multinivel); i++) {
                    t_queue* cola = list_get(colas_multinivel, i);
                    if (!queue_is_empty(cola)) { hay_proceso = true; break; }
                }
                if (hay_proceso) break;
            } else {
                if (!queue_is_empty(cola_ready)) break;
            }
            pthread_cond_wait(&cond_ready, &mutex_cond_ready);
        }
        pthread_mutex_unlock(&mutex_cond_ready);

        // Esperar a que haya una CPU libre
        pthread_mutex_lock(&mutex_cond_cpu_libre);
        while (1) {
            pthread_mutex_lock(&mutex_cpus);
            t_cpu_conectada* cpu_check = buscar_cpu_libre();
            pthread_mutex_unlock(&mutex_cpus);
            if (cpu_check != NULL) break;
            pthread_cond_wait(&cond_cpu_libre, &mutex_cond_cpu_libre);
        }
        pthread_mutex_unlock(&mutex_cond_cpu_libre);

        // Sacar proceso de READY según algoritmo
        t_proceso* proceso = NULL;
        pthread_mutex_lock(&mutex_ready);
        if (algoritmo_activo == CMN) {
            for (int i = 0; i < list_size(colas_multinivel); i++) {
                t_queue* cola = list_get(colas_multinivel, i);
                if (!queue_is_empty(cola)) {
                    proceso = queue_pop(cola);
                    break;
                }
            }
        } else {
            proceso = queue_pop(cola_ready);
        }
        pthread_mutex_unlock(&mutex_ready);

        if (proceso == NULL) continue;

        // Tomar una CPU libre y marcarla como ocupada
        pthread_mutex_lock(&mutex_cpus);
        t_cpu_conectada* cpu = buscar_cpu_libre();
        if (cpu == NULL) {
            // devolvemos el proceso a READY si lo tomó otro proceso 
            pthread_mutex_unlock(&mutex_cpus);
            pthread_mutex_lock(&mutex_ready);
            if (algoritmo_activo == CMN) {
                t_queue* cola = list_get(colas_multinivel, proceso->prioridad);
                list_add_in_index(cola->elements, 0, proceso);
            } else {
                list_add_in_index(cola_ready->elements, 0, proceso);
            }
            pthread_mutex_unlock(&mutex_ready);
            continue;
        }
        cpu->ocupada    = true;
        proceso->fd_cpu = cpu->fd;
        pthread_mutex_unlock(&mutex_cpus);

        // Cambiar estado y agregar a lista_exec
        proceso_transicion(proceso, EXEC);
        pthread_mutex_lock(&mutex_exec);
        list_add(lista_exec, proceso);
        pthread_mutex_unlock(&mutex_exec);

        // Mandar PID a la CPU
        t_msg_tipo op = MSG_SYSCALL_KERNEL;
        send(cpu->fd, &op, sizeof(t_msg_tipo), 0);
        send(cpu->fd, &proceso->pid, sizeof(uint32_t), 0);

        // Si es RR o CMN, lanzar timer de quantum
        if (algoritmo_activo == RR || algoritmo_activo == CMN) {
            pthread_t hilo;
            pthread_create(&hilo, NULL, hilo_timer_quantum, proceso);
            pthread_detach(hilo);
        }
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
    int fd_cpu_anterior = proceso->fd_cpu;

    // Sacar de EXEC y mandar a BLOCK
    pthread_mutex_lock(&mutex_exec);
    list_remove_element(lista_exec, proceso);
    pthread_mutex_unlock(&mutex_exec);

    proceso_transicion(proceso, BLOCK);

    pthread_mutex_lock(&mutex_block);
    list_add(lista_block, proceso);
    pthread_mutex_unlock(&mutex_block);

    proceso->fd_cpu = -1;
    if (fd_cpu_anterior != -1) {
        liberar_cpu(fd_cpu_anterior);
    }

    // Lanzar timer de suspensión (lo que ya teníamos)
    pthread_t hilo;
    pthread_create(&hilo, NULL, hilo_timer_suspension, proceso);
    pthread_detach(hilo);
}

void desbloquear_proceso(t_proceso* proceso) {

    pthread_mutex_lock(&mutex_block);
    list_remove_element(lista_block, proceso);
    pthread_mutex_unlock(&mutex_block);

    proceso_transicion(proceso, READY);

    log_info(logger, "## (%d) finalizó IO y pasa a READY", proceso->pid);

    pthread_mutex_lock(&mutex_ready);

    pthread_mutex_lock(&mutex_ready);
    if (algoritmo_activo == CMN) {
        t_queue* cola = list_get(colas_multinivel, proceso->prioridad);
        queue_push(cola, proceso);
    } else {
        queue_push(cola_ready, proceso);
    }
    pthread_mutex_unlock(&mutex_ready);

    // log obligatorio
    log_info(logger, "## (%d) finalizó IO y pasa a READY", proceso->pid);

    // despertar al corto plazo
    pthread_mutex_lock(&mutex_cond_ready);
    pthread_cond_signal(&cond_ready);
    pthread_mutex_unlock(&mutex_cond_ready);
}


// Crea un proceso nuevo en memoria
t_proceso* proceso_crear(uint32_t prioridad, char* path) {
    pthread_mutex_lock(&mutex_pid);
    uint32_t pid = proximo_pid++;
    pthread_mutex_unlock(&mutex_pid);

    t_proceso* p = malloc(sizeof(t_proceso));
    p->pid       = pid;
    p->prioridad = prioridad;
    p->estado    = NEW;
    p->fd_cpu    = -1;
    p->path      = strdup(path);
    return p;
}

// Busca un proceso por su PID en las listas donde puede estar
t_proceso* buscar_proceso_por_pid(uint32_t pid) {
    bool _coincide(void* elem) {
        return ((t_proceso*) elem)->pid == pid;
    }

    // Busca en EXEC
    pthread_mutex_lock(&mutex_exec);
    t_proceso* p = list_find(lista_exec, _coincide);
    pthread_mutex_unlock(&mutex_exec);
    if (p) return p;

    // Busca en BLOCK
    pthread_mutex_lock(&mutex_block);
    p = list_find(lista_block, _coincide);
    pthread_mutex_unlock(&mutex_block);
    if (p) return p;

    return NULL;
}

// planificador.c
void finalizar_proceso(uint32_t pid, char* motivo) {
    t_proceso* proceso = buscar_proceso_por_pid(pid);
    if (proceso == NULL) return;

    int fd_cpu_anterior = proceso->fd_cpu;  // guardamos antes de liberar

    liberar_mutexes_del_proceso(proceso);

    pthread_mutex_lock(&mutex_exec);
    list_remove_element(lista_exec, proceso);
    pthread_mutex_unlock(&mutex_exec);

    proceso_transicion(proceso, EXIT_STATE);
    log_info(logger, "## (%d) finalizó su ejecución con motivo de %s", pid, motivo);

    t_msg_tipo op_fin = MSG_EXIT;
    send(fd_kernel_memory, &op_fin, sizeof(t_msg_tipo), 0);
    send(fd_kernel_memory, &pid, sizeof(uint32_t), 0);

    // Liberar la CPU si estaba ejecutando
    if (fd_cpu_anterior != -1) {
        liberar_cpu(fd_cpu_anterior);
    }

    free(proceso->path);
    free(proceso);
}

void* hilo_timer_quantum(void* arg) {
    t_proceso* proceso = (t_proceso*) arg;
    uint32_t   pid_inicial = proceso->pid;
    int        fd_cpu_inicial = proceso->fd_cpu;

    usleep(quantum_ms * 1000);

    pthread_mutex_lock(&mutex_exec);

    // Verifica si el proceso sigue ejecutándose en la misma CPU
    if (proceso->estado == EXEC && proceso->fd_cpu == fd_cpu_inicial) {
        log_info(logger, "## (%d) - Desalojado por fin de quantum", pid_inicial);

        
        t_msg_tipo op = MSG_INTERRUPCION; // Mandar interrupción a la CPU
        send(fd_cpu_inicial, &op, sizeof(t_msg_tipo), 0);
    }

    pthread_mutex_unlock(&mutex_exec);
    return NULL;
}

void finalizar_todos_los_procesos() {
    // Finalizar los de EXEC
    pthread_mutex_lock(&mutex_exec);
    while (!list_is_empty(lista_exec)) {
        t_proceso* p = list_remove(lista_exec, 0);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        free(p->path);
        free(p);
    }
    pthread_mutex_unlock(&mutex_exec);

    // Finalizar los de READY
    pthread_mutex_lock(&mutex_ready);
    if (algoritmo_activo == CMN) {
        for (int i = 0; i < list_size(colas_multinivel); i++) {
            t_queue* cola = list_get(colas_multinivel, i);
            while (!queue_is_empty(cola)) {
                t_proceso* p = queue_pop(cola);
                proceso_transicion(p, EXIT_STATE);
                log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
                free(p->path);
                free(p);
            }
        }
    } else {
        while (!queue_is_empty(cola_ready)) {
            t_proceso* p = queue_pop(cola_ready);
            proceso_transicion(p, EXIT_STATE);
            log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
            free(p->path);
            free(p);
        }
    }
    pthread_mutex_unlock(&mutex_ready);

    // Finalizar BLOCK
    pthread_mutex_lock(&mutex_block);
    while (!list_is_empty(lista_block)) {
        t_proceso* p = list_remove(lista_block, 0);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        free(p->path);
        free(p);
    }
    pthread_mutex_unlock(&mutex_block);

    // Finalizar SUSP_BLOCK
    pthread_mutex_lock(&mutex_susp_block);
    while (!list_is_empty(lista_susp_block)) {
        t_proceso* p = list_remove(lista_susp_block, 0);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        free(p->path);
        free(p);
    }
    pthread_mutex_unlock(&mutex_susp_block);

    // Finalizar SUSP_READY
    pthread_mutex_lock(&mutex_susp_ready);
    while (!list_is_empty(lista_susp_ready)) {
        t_proceso* p = list_remove(lista_susp_ready, 0);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        free(p->path);
        free(p);
    }
    pthread_mutex_unlock(&mutex_susp_ready);

    // Finalizar NEW
    pthread_mutex_lock(&mutex_new);
    while (!queue_is_empty(cola_new)) {
        t_proceso* p = queue_pop(cola_new);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        free(p->path);
        free(p);
    }
    pthread_mutex_unlock(&mutex_new);
}

t_algoritmo obtener_algoritmo() {
    return algoritmo_activo;
}