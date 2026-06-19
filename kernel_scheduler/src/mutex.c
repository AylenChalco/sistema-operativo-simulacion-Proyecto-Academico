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
        
        //si el que está en el mutex tiene menos prioridad, se le cambia la prioridad al de mayor hasta que desaloje por
        //la herencia de prioridades
        if (obtener_algoritmo() == CMN && proceso->prioridad < m->dueño->prioridad) {
            cambiar_prioridad(m->dueño, proceso->prioridad);
        }
        
        // tomado, bloqueamos al proceso y lo metemos en cola del mutex
        queue_push(m->cola_espera, proceso);
        bloquear_proceso(proceso);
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

    // si hay alguien esperando, se lo damos
    if (!queue_is_empty(m->cola_espera)) {
        t_proceso* siguiente = queue_pop(m->cola_espera);
        m->dueño = siguiente;
        desbloquear_proceso(siguiente);
        log_info(logger, "## (%d) Toma el Mutex %s", siguiente->pid, nombre);
    }

    pthread_mutex_unlock(&mutex_mutexes);
}

void liberar_mutexes_del_proceso(t_proceso* proceso) {
    pthread_mutex_lock(&mutex_mutexes);

    for (int i = 0; i < list_size(mutexes_sistema); i++) {
        t_mutex* m = list_get(mutexes_sistema, i);

        if (m->dueño == proceso) {
            m->dueño = NULL;
            log_info(logger, "## (%d) Libera el Mutex %s", proceso->pid, m->nombre);

            if (!queue_is_empty(m->cola_espera)) {
                t_proceso* siguiente = queue_pop(m->cola_espera);
                m->dueño = siguiente;
                desbloquear_proceso(siguiente);
                log_info(logger, "## (%d) Toma el Mutex %s", siguiente->pid, m->nombre);
            }
        }

        bool _es(void* elem) { return elem == proceso; }
        list_remove_by_condition(m->cola_espera->elements, _es);
    }

    pthread_mutex_unlock(&mutex_mutexes);
}