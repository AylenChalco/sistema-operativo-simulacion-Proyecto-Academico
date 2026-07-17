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
int desalojos_compactacion_pendientes = 0;
pthread_mutex_t mutex_desalojos_compactacion = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_desalojos_compactacion = PTHREAD_COND_INITIALIZER;

// SUSPENSION TIME
int suspension_timeout;

bool queue_preemption = false;

// --- Semáforo para despertar la memoria ---
pthread_cond_t  cond_memoria       = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex_cond_memoria = PTHREAD_MUTEX_INITIALIZER;
bool evento_memoria_pendiente = false;   // 

// algoritmo activo
static t_algoritmo algoritmo_activo;
static int         quantum_ms;

typedef struct {
    uint32_t pid;
    int fd_cpu;
    uint64_t generacion_ejecucion;
} t_timer_quantum_args;

typedef struct {
    uint32_t pid;
    uint64_t generacion_bloqueo;
} t_timer_suspension_args;

static void iniciar_timer_quantum(
    uint32_t pid,
    uint32_t prioridad,
    int fd_cpu,
    uint64_t generacion_ejecucion
);

// para las colas del cmn
t_algoritmo* algoritmos_por_cola = NULL;
int          cantidad_colas = 0;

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
    log_info(logger, "## Inicio de compactación");

    pthread_mutex_lock(&mutex_compactacion);
    compactando = true;
    pthread_mutex_unlock(&mutex_compactacion);

    pthread_mutex_lock(&mutex_desalojos_compactacion);
    desalojos_compactacion_pendientes = 0;

    pthread_mutex_lock(&mutex_cpus);

    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

        if (!cpu->ocupada || cpu->esperando_respuesta_memoria) {//Las CPUs libres o esperando una respuesta de memoria no tienen ningún proceso que desalojar
            continue;
        }

        cpu->desalojo_compactacion_pendiente = true;
        desalojos_compactacion_pendientes++;

        if (cpu->interrupcion_pendiente) {//Si ya había una interrupción pendiente por otro motivo, también sirve para desalojar la CPU por compactación
            continue;
        }

        cpu->interrupcion_pendiente = true;

        bool enviado = enviar_mensaje_cpu_bajo_mutex_cpus(cpu, MSG_INTERRUPCION, NULL, 0);

        if (!enviado) {
            log_error(logger, "No se pudo solicitar el desalojo por compactacion a CPU %u", cpu->id);

            cpu->interrupcion_pendiente = false;
            cpu->desalojo_compactacion_pendiente = false;
            desalojos_compactacion_pendientes--;
        }
    }

    pthread_mutex_unlock(&mutex_cpus);

    while (desalojos_compactacion_pendientes > 0) {
        pthread_cond_wait(&cond_desalojos_compactacion, &mutex_desalojos_compactacion);
    }

    pthread_mutex_unlock(&mutex_desalojos_compactacion);
}


void fin_compactacion() {
    log_info(logger, "## Fin de compactación");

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
        cantidad_colas = num_colas;
        algoritmos_por_cola = malloc(num_colas * sizeof(t_algoritmo));
        for (int i = 0; i < num_colas; i++) {
            list_add(colas_multinivel, queue_create());
            if (strcmp(algoritmos_colas[i], "RR") == 0) {
                algoritmos_por_cola[i] = RR;
            } else {
                algoritmos_por_cola[i] = FIFO;
            }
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
        intentar_desalojo_por_prioridad(proceso);

        // despertar al planificador de corto plazo
        pthread_mutex_lock(&mutex_cond_ready);
        pthread_cond_signal(&cond_ready);
        pthread_mutex_unlock(&mutex_cond_ready);
    }
    return NULL;
}

bool cola_usa_quantum(uint32_t prioridad) {
    if (algoritmo_activo == CMN) {
        if (prioridad < (uint32_t) cantidad_colas)
            return algoritmos_por_cola[prioridad] == RR;
        return false;   // prioridad fuera de rango: no debería pasar
    }
    return algoritmo_activo == RR;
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

        //La compactación pudo haber comenzado mientras el planificador esperaba que quedara una CPU libre.
        pthread_mutex_lock(&mutex_compactacion);
        if (compactando) {
            pthread_mutex_unlock(&mutex_compactacion);
            continue;
        }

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

        if (proceso == NULL) {
            pthread_mutex_unlock(&mutex_compactacion);
            continue;
        }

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
            pthread_mutex_unlock(&mutex_compactacion);
            continue;
        }
        cpu->ocupada    = true;
        proceso->fd_cpu = cpu->fd;
        pthread_mutex_unlock(&mutex_cpus);

        // Cambiar estado y registrar una nueva ejecución del proceso
        proceso_transicion(proceso, EXEC);
        pthread_mutex_lock(&mutex_exec);
        proceso->generacion_ejecucion++;

        uint32_t pid_despachado = proceso->pid;
        uint32_t prioridad_despachada = proceso->prioridad;
        int fd_cpu_despachada = proceso->fd_cpu;
        uint64_t generacion_despachada = proceso->generacion_ejecucion;
        list_add(lista_exec, proceso);
        pthread_mutex_unlock(&mutex_exec);

        // Mandar PID a la CPU
        bool enviado = enviar_mensaje_cpu(fd_cpu_despachada, MSG_SYSCALL_KERNEL, &pid_despachado, sizeof(uint32_t));
        if (!enviado) {
            log_error(logger, "No se pudo enviar el proceso %u a la CPU", pid_despachado);
        }

        pthread_mutex_unlock(&mutex_compactacion);

        iniciar_timer_quantum(pid_despachado, prioridad_despachada, fd_cpu_despachada, generacion_despachada);
    }
    return NULL;
}

bool mas_prioritario_primero(void* a, void* b) {
    t_proceso* p1 = (t_proceso*) a;
    t_proceso* p2 = (t_proceso*) b;
    return p1->prioridad <= p2->prioridad;
}


void* hilo_mediano_plazo(void* arg) {
    while (1) {
        // esperar a que KM avise que hay memoria disponible
        pthread_mutex_lock(&mutex_cond_memoria);
        while (!evento_memoria_pendiente) {
            pthread_cond_wait(&cond_memoria, &mutex_cond_memoria);
        }
        evento_memoria_pendiente = false;   // consumimos el evento
        pthread_mutex_unlock(&mutex_cond_memoria);
        if (hay_mem_alloc_pendiente()) continue;

        pthread_mutex_lock(&mutex_susp_ready);

        // ordenar la lista de suspendidos por prioridad
        list_sort(lista_susp_ready, mas_prioritario_primero);

        // Recorrer la lista ordenada y solicitar una sola vez la des-suspensión de cada proceso
        for (int i = 0; i < list_size(lista_susp_ready); i++) {
            t_proceso* p = list_get(lista_susp_ready, i);

            if (p->desuspension_en_curso) continue;

            p->desuspension_en_curso = true;

            t_msg_tipo op = MSG_DES_SUSPENDER_PROCESO;
            ssize_t bytes_op = send(fd_kernel_memory, &op, sizeof(t_msg_tipo), 0);
            ssize_t bytes_pid = -1;

            if (bytes_op == sizeof(t_msg_tipo)) {
                bytes_pid = send(fd_kernel_memory, &p->pid, sizeof(uint32_t), 0);
            }

            if (bytes_op != sizeof(t_msg_tipo) || bytes_pid != sizeof(uint32_t)) {
                p->desuspension_en_curso = false;
                log_error(logger, "No se pudo solicitar la des-suspensión del PID %u", p->pid);
            }
        }

        pthread_mutex_unlock(&mutex_susp_ready);
    }
}

void* hilo_timer_suspension(void* arg) {
    t_timer_suspension_args datos = *(t_timer_suspension_args*) arg;
    free(arg);

    usleep(suspension_timeout * 1000);

    bool suspendido = false;

    pthread_mutex_lock(&mutex_block);

    // Buscar el proceso por pid. Si ya no está en BLOCK, se desbloqueó o terminó, no hacemos nada.
    t_proceso* proceso = NULL;
    for (int i = 0; i < list_size(lista_block); i++) {
        t_proceso* p = list_get(lista_block, i);
        if (p->pid == datos.pid && p->estado == BLOCK && p->generacion_bloqueo == datos.generacion_bloqueo) {
            proceso = p;
            break;
        }
    }

    if (proceso != NULL) {
        list_remove_element(lista_block, proceso);       // sale de BLOCK
        proceso_transicion(proceso, SUSP_BLOCK);         // de BLOCK a SUSP BLOCK

        pthread_mutex_lock(&mutex_susp_block);
        list_add(lista_susp_block, proceso);             // entra a SUSP BLOCK
        pthread_mutex_unlock(&mutex_susp_block);

        suspendido = true;
    }

    pthread_mutex_unlock(&mutex_block);

    // Avisar a KM que mueva los segmentos del proceso a SWAP (fuera del lock)
    if (suspendido) {
        t_msg_tipo op = MSG_SUSPENDER_PROCESO;
        send(fd_kernel_memory, &op, sizeof(t_msg_tipo), 0);
        send(fd_kernel_memory, &datos.pid, sizeof(uint32_t), 0);
    }

    return NULL;
}

void bloquear_proceso(t_proceso* proceso) {
    int fd_cpu_anterior = proceso->fd_cpu;

    // Sacar de EXEC y mandar a BLOCK
    pthread_mutex_lock(&mutex_exec);
    list_remove_element(lista_exec, proceso);
    pthread_mutex_unlock(&mutex_exec);

    proceso_transicion(proceso, BLOCK);

    //Cada entrada a BLOCK recibe una generación distinta, para que un timer viejo no pueda suspender a un proceso actual.
    pthread_mutex_lock(&mutex_block);
    proceso->generacion_bloqueo++;
    uint32_t pid = proceso->pid;
    uint64_t generacion_bloqueo = proceso->generacion_bloqueo;
    list_add(lista_block, proceso);
    pthread_mutex_unlock(&mutex_block);

    proceso->fd_cpu = -1;
    if (fd_cpu_anterior != -1) {
        limpiar_interrupcion_pendiente_cpu(fd_cpu_anterior);
        liberar_cpu(fd_cpu_anterior);
    }

     t_timer_suspension_args* args = malloc(sizeof(t_timer_suspension_args));

     if (args == NULL) {
        log_error(logger, "No se pudo reservar memoria para el timer de suspensión del proceso %u", pid);
        return;
    }

    args->pid = pid;
    args->generacion_bloqueo = generacion_bloqueo;

    pthread_t hilo;

    int resultado = pthread_create(&hilo, NULL, hilo_timer_suspension, args);

    if (resultado != 0) {
        log_error(logger, "No se pudo crear el timer de suspensión del proceso %u", pid);
        free(args);
        return;
    }

    pthread_detach(hilo);
}

void desbloquear_proceso(t_proceso* proceso) {

    // Si estaba suspendido, SUSP BLOCK a SUSP.READY
    if (proceso->estado == SUSP_BLOCK) {
        pthread_mutex_lock(&mutex_susp_block);
        list_remove_element(lista_susp_block, proceso);
        pthread_mutex_unlock(&mutex_susp_block);

        proceso_transicion(proceso, SUSP_READY);

        pthread_mutex_lock(&mutex_susp_ready);
        list_add(lista_susp_ready, proceso);
        pthread_mutex_unlock(&mutex_susp_ready);

        // NUEVO: despertar al mediano plazo, por si la señal de
        // MEMORIA_DISPONIBLE ya se disparó antes de que el proceso
        // llegara a esta lista.
        pthread_mutex_lock(&mutex_cond_memoria);
        evento_memoria_pendiente = true;
        pthread_cond_signal(&cond_memoria);
        pthread_mutex_unlock(&mutex_cond_memoria);

        return;   // queda en SUSP READY hasta que el mediano plazo lo des suspenda
    }

    pthread_mutex_lock(&mutex_block);
    list_remove_element(lista_block, proceso);
    pthread_mutex_unlock(&mutex_block);

    proceso_transicion(proceso, READY);

    pthread_mutex_lock(&mutex_ready);

    if (algoritmo_activo == CMN) {
        t_queue* cola = list_get(colas_multinivel, proceso->prioridad);
        queue_push(cola, proceso);
    } else {
        queue_push(cola_ready, proceso);
    }
    pthread_mutex_unlock(&mutex_ready);

    intentar_desalojo_por_prioridad(proceso);

    // despertar al corto plazo
    pthread_mutex_lock(&mutex_cond_ready);
    pthread_cond_signal(&cond_ready);
    pthread_mutex_unlock(&mutex_cond_ready);
}

void des_suspender_a_ready(uint32_t pid) {
    // Buscar el proceso en SUSP READY por pid
    t_proceso* proceso = NULL;
    pthread_mutex_lock(&mutex_susp_ready);
    for (int i = 0; i < list_size(lista_susp_ready); i++) {
        t_proceso* p = list_get(lista_susp_ready, i);
        if (p->pid == pid) { proceso = p; break; }
    }
    if (proceso != NULL) list_remove_element(lista_susp_ready, proceso);
    pthread_mutex_unlock(&mutex_susp_ready);

    if (proceso == NULL) return;   // por las dudas

    proceso->desuspension_en_curso = false;
    proceso_transicion(proceso, READY); 

    pthread_mutex_lock(&mutex_ready);
    if (algoritmo_activo == CMN) {
        t_queue* cola = list_get(colas_multinivel, proceso->prioridad);
        queue_push(cola, proceso);
    } else {
        queue_push(cola_ready, proceso);
    }
    pthread_mutex_unlock(&mutex_ready);

    // despierto al corto plazo 
    pthread_mutex_lock(&mutex_cond_ready);
    pthread_cond_signal(&cond_ready);
    pthread_mutex_unlock(&mutex_cond_ready);
}


//ya no sirve
void reencolar_proceso_despues_de_syscall(t_proceso* proceso) {
    if (proceso == NULL || proceso->estado != EXEC) return;
    int fd_cpu_anterior = proceso->fd_cpu;

    // El proceso terminó la syscall y deja el estado EXEC.
    pthread_mutex_lock(&mutex_exec);
    list_remove_element(lista_exec, proceso);
    pthread_mutex_unlock(&mutex_exec);

    proceso->fd_cpu = -1;
    proceso_transicion(proceso, READY);

    // Se vuelve a insertar según el algoritmo de planificación activo.
    pthread_mutex_lock(&mutex_ready);

    if (algoritmo_activo == CMN) {
        t_queue* cola = list_get(colas_multinivel, proceso->prioridad);
        queue_push(cola, proceso);
    } else {
        queue_push(cola_ready, proceso);
    }

    pthread_mutex_unlock(&mutex_ready);

    if (fd_cpu_anterior != -1) liberar_cpu(fd_cpu_anterior);

    // Se despierta al planificador de corto plazo.
    pthread_mutex_lock(&mutex_cond_ready);
    pthread_cond_signal(&cond_ready);
    pthread_mutex_unlock(&mutex_cond_ready);
}

void continuar_en_misma_cpu(t_proceso* proceso) {
    // Si se bloqueó, no se vuelve a despachar
    if (proceso->estado != EXEC) return;

    pthread_mutex_lock(&mutex_exec);

    proceso->generacion_ejecucion++;

    uint32_t pid = proceso->pid;
    uint32_t prioridad = proceso->prioridad;
    int fd_cpu = proceso->fd_cpu;
    uint64_t generacion = proceso->generacion_ejecucion;

    pthread_mutex_unlock(&mutex_exec);

    bool enviado = enviar_mensaje_cpu(fd_cpu, MSG_SYSCALL_KERNEL, &pid, sizeof(uint32_t));

    if (!enviado) {
        log_error(logger, "No se pudo devolver el proceso %u a la CPU", pid);
        return;
    }

    iniciar_timer_quantum(pid, prioridad, fd_cpu, generacion);
}

void bloquear_proceso_por_memoria(t_proceso* proceso) {

    if (proceso == NULL || proceso->fd_cpu == -1) {// Una syscall de memoria solo puede realizarse si el proceso existe y tiene una CPU actualmente asignada.
        log_error(logger, "No se puede bloquear un proceso de memoria sin CPU asignada");
        return;
    }

    int fd_cpu_reservada = proceso->fd_cpu;
    proceso->fd_cpu_memoria = fd_cpu_reservada;
      
    //deja temporalmente la lista de EXEC mientras Kernel Memory resuelve MEM_ALLOC o MEM_FREE.
    pthread_mutex_lock(&mutex_exec);
    list_remove_element(lista_exec, proceso);
    pthread_mutex_unlock(&mutex_exec);

    proceso_transicion(proceso, BLOCK);

    pthread_mutex_lock(&mutex_block);
    proceso->generacion_bloqueo++;// se cuentan la cantidad de bloqueos para invalidar timers anteriores
    list_add(lista_block, proceso);
    pthread_mutex_unlock(&mutex_block);

    limpiar_interrupcion_pendiente_cpu(fd_cpu_reservada);

    pthread_mutex_lock(&mutex_cpus);
    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

        if (cpu->fd == fd_cpu_reservada) {
            cpu->ocupada = true;
            cpu->esperando_respuesta_memoria = true;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_cpus);
}

bool reanudar_proceso_en_misma_cpu(t_proceso* proceso) {

    if (proceso == NULL || proceso->fd_cpu == -1) {
        log_error(logger, "El proceso no tiene una CPU reservada para continuar");
        return false;
    }

    int fd_cpu_reservada = proceso->fd_cpu;
    bool cpu_encontrada = false;

    pthread_mutex_lock(&mutex_cpus);

    for (int i = 0; i < list_size(cpus_conectadas); i++) { //busca cual fue la CPU que realizó la syscal MEM_ALLOC o MEM_FREE.
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

        if (cpu->fd == fd_cpu_reservada) {
            cpu->esperando_respuesta_memoria = false;
            cpu->ocupada = true;
            cpu_encontrada = true;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_cpus);

    if (!cpu_encontrada) {
        log_error(logger, "No se encontró la CPU reservada para el proceso %u", proceso->pid);
        return false;
    }

    proceso->fd_cpu_memoria = -1;
    proceso->mem_alloc_listo_para_reanudar = false;

    //Elimina el proceso de BLOCK, pero no lo envia a READY, porque READY permitiría que otra CPU tome el proceso.
    pthread_mutex_lock(&mutex_block);
    list_remove_element(lista_block, proceso);
    pthread_mutex_unlock(&mutex_block);

    // La syscall terminó y el proceso vuelve directamente a EXEC.
    proceso_transicion(proceso, EXEC);

    pthread_mutex_lock(&mutex_exec);
    proceso->generacion_ejecucion++;

    uint32_t pid = proceso->pid;
    uint32_t prioridad = proceso->prioridad;
    uint64_t generacion = proceso->generacion_ejecucion;

    list_add(lista_exec, proceso);
    pthread_mutex_unlock(&mutex_exec);

    bool enviado = enviar_mensaje_cpu(fd_cpu_reservada, MSG_SYSCALL_KERNEL, &pid, sizeof(uint32_t));

    if (!enviado) {
        log_error(logger, "No se pudo devolver el proceso %u a su CPU reservada", pid);
        return false;
    }

    iniciar_timer_quantum(pid, prioridad, fd_cpu_reservada, generacion);

    return true;
}

void intentar_desalojo_por_prioridad(t_proceso* recien_llegado) {
    // Solo en CMN y con desalojo entre colas habilitado
    if (obtener_algoritmo() != CMN || !queue_preemption) return;
    uint32_t pid_victima = 0;
    uint32_t prioridad_victima = 0;
    int      fd_victima = -1;
    bool     hay_victima = false;

    pthread_mutex_lock(&mutex_exec);
    t_proceso* victima = NULL;
    for (int i = 0; i < list_size(lista_exec); i++) {
        t_proceso* p = list_get(lista_exec, i);
        if (victima == NULL || p->prioridad > victima->prioridad) {
            victima = p;
        }
    }
    if (victima != NULL) {
        pid_victima       = victima->pid;
        prioridad_victima = victima->prioridad;
        fd_victima        = victima->fd_cpu;
        hay_victima       = true;
    }
    pthread_mutex_unlock(&mutex_exec);

    if (!hay_victima || prioridad_victima <= recien_llegado->prioridad) {
        return;
    }

    //log obli.
    log_info(logger,
        "## (%u) Prioridad: %u - Desalojado por cola más prioritaria por el proceso %u con prioridad %u",
        pid_victima, prioridad_victima, recien_llegado->pid, recien_llegado->prioridad);

    pthread_mutex_lock(&mutex_cpus);
    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);
        if (cpu->fd == fd_victima && !cpu->interrupcion_pendiente) {
            cpu->interrupcion_pendiente = true;
            cpu->desalojo_prioridad_pendiente = true;

            bool enviado = enviar_mensaje_cpu_bajo_mutex_cpus(cpu, MSG_INTERRUPCION, NULL, 0);

            if (!enviado) {
                log_error(logger, "No se pudo interrumpir a la CPU %u por prioridad", cpu->id);
                cpu->interrupcion_pendiente = false;
                cpu->desalojo_prioridad_pendiente = false;
            }
            break;
        }
    }
    pthread_mutex_unlock(&mutex_cpus);
}

void cambiar_prioridad(t_proceso* proceso, uint32_t nueva_prioridad) {
    if (proceso->prioridad == nueva_prioridad) return; 

    // log obli.
    log_info(logger, "## %d Cambio de prioridad: %d - %d",
             proceso->pid, proceso->prioridad, nueva_prioridad);

     pthread_mutex_lock(&mutex_ready);

    if (algoritmo_activo == CMN) {
        //checkeo si estaba en ready desde la cola. (antes lo tenia en el if pero podia fallar por condicion de carrera)
        t_queue* cola_vieja = list_get(colas_multinivel, proceso->prioridad);
        bool estaba_en_ready = list_remove_element(cola_vieja->elements, proceso);

        if (estaba_en_ready) {
            t_queue* cola_nueva = list_get(colas_multinivel, nueva_prioridad);
            queue_push(cola_nueva, proceso);
        }
    }

    proceso->prioridad = nueva_prioridad;

    pthread_mutex_unlock(&mutex_ready);
}

static void destruir_proceso(t_proceso* proceso) {
    if (proceso == NULL) return;

    free(proceso->contenido_stdin_pendiente);
    free(proceso->path);
    free(proceso);
}

// Crea un proceso nuevo en memoria
t_proceso* proceso_crear(uint32_t prioridad, char* path) {
    pthread_mutex_lock(&mutex_pid);
    uint32_t pid = proximo_pid++;
    pthread_mutex_unlock(&mutex_pid);

    t_proceso* p = malloc(sizeof(t_proceso));
    p->pid       = pid;
    p->prioridad = prioridad;
    p->prioridad_original = prioridad;
    p->generacion_ejecucion = 0;
    p->generacion_bloqueo = 0;
    p->estado    = NEW;
    p->fd_cpu    = -1;
    p->path      = strdup(path);
    p->io_pendiente = IO_PENDIENTE_NINGUNA;
    p->direccion_io = 0;
    p->tamanio_io = 0;
    p->contenido_stdin_pendiente = NULL;
    p->tamanio_stdin_pendiente = 0;
    p->desuspension_en_curso = false;
    p->mem_alloc_pendiente = false;
    p->mem_alloc_solicitud_en_curso = false;
    p->mem_alloc_id_segmento = 0;
    p->mem_alloc_tamanio = 0;
    p->fd_cpu_memoria = -1;
    p->mem_alloc_listo_para_reanudar = false;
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

    // Busca en SUSP_BLOCK   
    pthread_mutex_lock(&mutex_susp_block);
    p = list_find(lista_susp_block, _coincide);
    pthread_mutex_unlock(&mutex_susp_block);
    if (p) return p;

    // Busca en SUSP_READY   
    pthread_mutex_lock(&mutex_susp_ready);
    p = list_find(lista_susp_ready, _coincide);
    pthread_mutex_unlock(&mutex_susp_ready);
    if (p) return p;

    return NULL;
}

bool hay_mem_alloc_pendiente(void) {
    bool hay_pedido = false;

    pthread_mutex_lock(&mutex_block);

    for (int i = 0; i < list_size(lista_block); i++) {
        t_proceso* proceso = list_get(lista_block, i);

        if (proceso->mem_alloc_pendiente) {
            hay_pedido = true;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_block);
    return hay_pedido;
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
        limpiar_interrupcion_pendiente_cpu(fd_cpu_anterior);
        liberar_cpu(fd_cpu_anterior);
    }

    destruir_proceso(proceso);
}

static void iniciar_timer_quantum(uint32_t pid, uint32_t prioridad, int fd_cpu, uint64_t generacion_ejecucion) {
    // Solo las colas RR necesitan timer de quantum
    if (!cola_usa_quantum(prioridad)) return;

    t_timer_quantum_args* args = malloc(sizeof(t_timer_quantum_args));

    if (args == NULL) {
        log_error(logger, "No se pudo reservar memoria para el timer de quantum del proceso %u", pid);
        return;
    }

    args->pid = pid;
    args->fd_cpu = fd_cpu;
    args->generacion_ejecucion = generacion_ejecucion;

    pthread_t hilo;

    int resultado = pthread_create(&hilo, NULL, hilo_timer_quantum, args);

    if (resultado != 0) {
        log_error(logger, "No se pudo crear el timer de quantum del proceso %u", pid);
        free(args);
        return;
    }

    pthread_detach(hilo);
}

void* hilo_timer_quantum(void* arg) {
    t_timer_quantum_args datos = *(t_timer_quantum_args*) arg;
    free(arg);
    usleep(quantum_ms * 1000);

    // Se verifica que el proceso continúe en la misma ejecución para la cual fue creado este timer
    pthread_mutex_lock(&mutex_exec);

    bool misma_ejecucion = false;

    for (int i = 0; i < list_size(lista_exec); i++) {
        t_proceso* proceso = list_get(lista_exec, i);

        if (proceso->pid == datos.pid &&
            proceso->estado == EXEC &&
            proceso->fd_cpu == datos.fd_cpu &&
            proceso->generacion_ejecucion == datos.generacion_ejecucion
        ) {
            misma_ejecucion = true;
            break;
        }
    }

    if (!misma_ejecucion) {
        pthread_mutex_unlock(&mutex_exec);
        return NULL;
    }

    pthread_mutex_lock(&mutex_cpus);

    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);

        if (cpu->fd != datos.fd_cpu || !cpu->ocupada) continue;
        if (cpu->interrupcion_pendiente) break;

        cpu->interrupcion_pendiente = true;

        bool enviado = enviar_mensaje_cpu_bajo_mutex_cpus(cpu, MSG_INTERRUPCION, NULL, 0);

        if (!enviado) {
            log_error(logger, "No se pudo enviar la interrupcion por fin de quantum del proceso %u a la CPU %u", datos.pid, cpu->id);
            cpu->interrupcion_pendiente = false;
        }

        break;
    }

    pthread_mutex_unlock(&mutex_cpus);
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
        destruir_proceso(p);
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
                destruir_proceso(p);
            }
        }
    } else {
        while (!queue_is_empty(cola_ready)) {
            t_proceso* p = queue_pop(cola_ready);
            proceso_transicion(p, EXIT_STATE);
            log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
            destruir_proceso(p);
        }
    }
    pthread_mutex_unlock(&mutex_ready);

    // Finalizar BLOCK
    pthread_mutex_lock(&mutex_block);
    while (!list_is_empty(lista_block)) {
        t_proceso* p = list_remove(lista_block, 0);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        destruir_proceso(p);;
    }
    pthread_mutex_unlock(&mutex_block);

    // Finalizar SUSP_BLOCK
    pthread_mutex_lock(&mutex_susp_block);
    while (!list_is_empty(lista_susp_block)) {
        t_proceso* p = list_remove(lista_susp_block, 0);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        destruir_proceso(p);
    }
    pthread_mutex_unlock(&mutex_susp_block);

    // Finalizar SUSP_READY
    pthread_mutex_lock(&mutex_susp_ready);
    while (!list_is_empty(lista_susp_ready)) {
        t_proceso* p = list_remove(lista_susp_ready, 0);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        destruir_proceso(p);
    }
    pthread_mutex_unlock(&mutex_susp_ready);

    // Finalizar NEW
    pthread_mutex_lock(&mutex_new);
    while (!queue_is_empty(cola_new)) {
        t_proceso* p = queue_pop(cola_new);
        proceso_transicion(p, EXIT_STATE);
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", p->pid);
        destruir_proceso(p);
    }
    pthread_mutex_unlock(&mutex_new);
}

t_algoritmo obtener_algoritmo() {
    return algoritmo_activo;
}

void limpiar_interrupcion_pendiente_cpu(int fd_cpu) {
    pthread_mutex_lock(&mutex_cpus);
    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        t_cpu_conectada* cpu = list_get(cpus_conectadas, i);
        if (cpu->fd == fd_cpu) {
            cpu->interrupcion_pendiente = false;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_cpus);
}