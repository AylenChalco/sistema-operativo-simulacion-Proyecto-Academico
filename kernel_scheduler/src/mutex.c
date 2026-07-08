#include "mutex.h"
#include "planificador.h"

extern t_log* logger;

t_list*         mutexes_sistema;
pthread_mutex_t mutex_mutexes = PTHREAD_MUTEX_INITIALIZER;

void mutex_init() {
    mutexes_sistema = list_create();
}

// busca un mutex por nombre
static t_mutex* buscar_mutex(char* nombre) {
    bool _coincide(void* elem) {
        t_mutex* m = (t_mutex*) elem;
        return strcmp(m->nombre, nombre) == 0;
    }
    return list_find(mutexes_sistema, _coincide);
}

// Restaura las prioridades originales y vuelve a aplicar la herencia considerando todos los mutexes y sus procesos en espera
static void recalcular_herencia_prioridades(void) {
    if (obtener_algoritmo() != CMN) return;

    // Primero se eliminan las herencias anteriores para recalcularlas desde el estado actual de los mutex
    for (int i = 0; i < list_size(mutexes_sistema); i++) {
        t_mutex* m = list_get(mutexes_sistema, i);

        if (m->dueño != NULL) {
            cambiar_prioridad(m->dueño, m->dueño->prioridad_original);
        }

        for (int j = 0; j < list_size(m->cola_espera->elements); j++) {
            t_proceso* proceso = list_get(m->cola_espera->elements, j);
            cambiar_prioridad(proceso, proceso->prioridad_original);
        }
    }

    bool hubo_cambios;

    do {
        hubo_cambios = false;

        for (int i = 0; i < list_size(mutexes_sistema); i++) {
            t_mutex* m = list_get(mutexes_sistema, i);

            if (m->dueño == NULL) {
                continue;
            }

            for (int j = 0; j < list_size(m->cola_espera->elements); j++) {
                t_proceso* proceso_esperando = list_get(m->cola_espera->elements, j);

                if (proceso_esperando->prioridad < m->dueño->prioridad) {
                    cambiar_prioridad(m->dueño, proceso_esperando->prioridad);
                    hubo_cambios = true;
                }
            }
        }
    } while (hubo_cambios);
}

void mutex_create(t_proceso* proceso, char* nombre) {
    pthread_mutex_lock(&mutex_mutexes);

    if (buscar_mutex(nombre) != NULL) {
        log_warning(logger, "## Mutex %s ya existe", nombre);
        pthread_mutex_unlock(&mutex_mutexes);
        return;
    }

    t_mutex* nuevo = malloc(sizeof(t_mutex));
    nuevo->nombre      = strdup(nombre);
    nuevo->dueño       = NULL;
    nuevo->cola_espera = queue_create();

    list_add(mutexes_sistema, nuevo);
    pthread_mutex_unlock(&mutex_mutexes);

    log_info(logger, "## Mutex %s creado", nombre);
}

void mutex_lock(t_proceso* proceso, char* nombre) {
    pthread_mutex_lock(&mutex_mutexes);
    t_mutex* m = buscar_mutex(nombre);
    if (m == NULL) {
        log_warning(logger, "## Mutex %s no existe", nombre);
        pthread_mutex_unlock(&mutex_mutexes);
        return;
    }

    if (m->dueño == NULL) {
        // libre, se lo damos
        m->dueño = proceso;
        log_info(logger, "## (%d) Toma el Mutex %s", proceso->pid, nombre);
    } else {
        // tomado, bloqueamos al proceso y lo metemos en cola del mutex
        queue_push(m->cola_espera, proceso);
        bloquear_proceso(proceso);

        recalcular_herencia_prioridades();
    }

    pthread_mutex_unlock(&mutex_mutexes);
}

void mutex_unlock(t_proceso* proceso, char* nombre) {
    pthread_mutex_lock(&mutex_mutexes);
    t_mutex* m = buscar_mutex(nombre);
    if (m == NULL) {
        log_warning(logger, "## Mutex %s no existe", nombre);
        pthread_mutex_unlock(&mutex_mutexes);
        return;
    }

    if (m->dueño != proceso) {
        log_warning(logger, "## (%d) intentó liberar Mutex %s que no le pertenece", 
                    proceso->pid, nombre);
        pthread_mutex_unlock(&mutex_mutexes);
        return;
    }

    log_info(logger, "## (%d) Libera el Mutex %s", proceso->pid, nombre);
    m->dueño = NULL;

    //si el proceso heredo vuelve a la prioridad original.
    if (obtener_algoritmo() == CMN) {
        cambiar_prioridad(proceso, proceso->prioridad_original);
    }

    t_proceso* siguiente = NULL;
    
    // si hay alguien esperando, se lo damos
    if (!queue_is_empty(m->cola_espera)) {
        siguiente = queue_pop(m->cola_espera);
        m->dueño = siguiente;
    }

    // Se calcula la prioridad antes de insertar al nuevo dueño en la cola READY correspondiente
    recalcular_herencia_prioridades();

    if (siguiente != NULL) {
        desbloquear_proceso(siguiente);
        log_info(logger, "## (%d) Toma el Mutex %s", siguiente->pid, nombre);
    }

    pthread_mutex_unlock(&mutex_mutexes);
}

void liberar_mutexes_del_proceso(t_proceso* proceso) {
    pthread_mutex_lock(&mutex_mutexes);

    t_list* procesos_a_desbloquear = list_create();
    t_list* mutexes_transferidos = list_create();

    for (int i = 0; i < list_size(mutexes_sistema); i++) {
        t_mutex* m = list_get(mutexes_sistema, i);

        // Si el proceso estaba esperando este mutex, se elimina de la cola.
        bool _es_el_proceso(void* elemento) {
            return elemento == proceso;
        }

        list_remove_by_condition(m->cola_espera->elements, _es_el_proceso);

        if (m->dueño == proceso) {
            m->dueño = NULL;
            log_info(logger, "## (%d) Libera el Mutex %s", proceso->pid, m->nombre);

            if (!queue_is_empty(m->cola_espera)) {
                t_proceso* siguiente = queue_pop(m->cola_espera);
                m->dueño = siguiente;
                list_add(procesos_a_desbloquear, siguiente);
                list_add(mutexes_transferidos, m);
            }
        }
    }

    //Se recalculan todas las prioridades después de eliminar al proceso de los mutexes del sistema
    recalcular_herencia_prioridades();

    for (int i = 0; i < list_size(procesos_a_desbloquear); i++) {
        t_proceso* siguiente = list_get(procesos_a_desbloquear, i);
        t_mutex* mutex_transferido = list_get(mutexes_transferidos, i);

        desbloquear_proceso(siguiente);

        log_info(logger, "## (%d) Toma el Mutex %s", siguiente->pid, mutex_transferido->nombre);
    }

    list_destroy(procesos_a_desbloquear);
    list_destroy(mutexes_transferidos);

    pthread_mutex_unlock(&mutex_mutexes);
}