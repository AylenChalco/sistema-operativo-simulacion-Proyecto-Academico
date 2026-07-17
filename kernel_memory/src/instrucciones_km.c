#include "instrucciones_km.h"

t_list*         lista_procesos_km;
pthread_mutex_t mutex_procesos_km = PTHREAD_MUTEX_INITIALIZER;

t_list* lista_huecos_libres;
pthread_mutex_t mutex_memoria_usuario = PTHREAD_MUTEX_INITIALIZER;

static uint32_t memoria_total = 0;

t_list* lista_memory_sticks;
pthread_mutex_t mutex_memory_sticks;

int fd_swap = -1;
uint32_t swap_block_size = 0;
uint32_t swap_file_size = 0;
pthread_mutex_t mutex_swap = PTHREAD_MUTEX_INITIALIZER;

// Bitmap de bloques de SWAP: 0 = libre, 1 = ocupado
static uint8_t* bitmap_swap = NULL;
static uint32_t cantidad_bloques_swap = 0;

static void liberar_segmentos_swap(t_list* segmentos_swap);

static void revertir_des_suspension_parcial(
    t_proceso_km* proceso,
    t_list* huecos_para_rollback
);

void km_init() {
    lista_procesos_km = list_create();
    lista_huecos_libres = list_create();
    lista_memory_sticks = list_create();
    pthread_mutex_init(&mutex_memory_sticks, NULL);
}

static uint32_t _match_pid;  // variable auxiliar para el pid a buscar
// Busco un proceso por PID — uso interno
static bool _match_proceso(void* e) {
    return ((t_proceso_km*)e)->pid == _match_pid;
}

static t_proceso_km* buscar_proceso(uint32_t pid) {
    _match_pid = pid;
    return list_find(lista_procesos_km, _match_proceso);
}

//Busca el hueco según la estrategia seleccionada en config
static int buscar_indice_hueco(uint32_t tamanio) {
    char* estrategia = config_get_string_value(config, "ALLOCATION_STRATEGY");

    int indice_elegido = -1;

    for (int i = 0; i < list_size(lista_huecos_libres); i++) {
        t_hueco_libre* hueco = list_get(lista_huecos_libres, i);

        if (hueco->tamanio < tamanio) {
            continue;
        }

        if (indice_elegido == -1) {
            indice_elegido = i;
            continue;
        }

        t_hueco_libre* elegido = list_get(lista_huecos_libres, indice_elegido);

        if (strcmp(estrategia, "BEST") == 0) {
            if (hueco->tamanio < elegido->tamanio) {
                indice_elegido = i;
            }
        } else if (strcmp(estrategia, "WORST") == 0) {
            if (hueco->tamanio > elegido->tamanio) {
                indice_elegido = i;
            }
        }
    }

    return indice_elegido;
}

//Supone que mutex_memoria_usuario ya esta bloqueado. Por eso no intenta bloquearlo nuevamente.
static uint32_t calcular_memoria_libre_sin_lock(void) {
    uint32_t total = 0;

    for (int i = 0; i < list_size(lista_huecos_libres); i++) {
        t_hueco_libre* hueco = list_get(lista_huecos_libres, i);

        total += hueco->tamanio; // Cada hueco representa una region de memoria disponible.
    }

    return total;
}

//evita que se le asigne el mismo segmento mas de una vez a un proceso
static bool proceso_ya_tiene_segmento(t_proceso_km* proceso, uint32_t id_segmento) {
    for (int i = 0; i < list_size(proceso->tabla_segmentos); i++) {
        t_segmento* segmento = list_get(proceso->tabla_segmentos, i);

        if (segmento->id == id_segmento) {
            return true;
        }
    }

    return false;
}

//Compara sementos segun su base (para compactación)
static bool segmento_tiene_menor_base(void* elemento_a, void* elemento_b) {
    t_segmento* segmento_a = elemento_a;
    t_segmento* segmento_b = elemento_b;

    return segmento_a->base < segmento_b->base;
}

static void unir_huecos_contiguos(void) {
    bool hubo_cambios = true;

    while (hubo_cambios) {
        hubo_cambios = false;

        for (int i = 0; i < list_size(lista_huecos_libres); i++) {
            t_hueco_libre* a = list_get(lista_huecos_libres, i);

            for (int j = 0; j < list_size(lista_huecos_libres); j++) {
                if (i == j) {
                    continue;
                }

                t_hueco_libre* b = list_get(lista_huecos_libres, j);

                if (a->base + a->tamanio == b->base) {
                    a->tamanio += b->tamanio;
                    list_remove(lista_huecos_libres, j);
                    free(b);
                    hubo_cambios = true;
                    break;
                }
            }

            if (hubo_cambios) {
                break;
            }
        }
    }
}


 //Revierte todos los segmentos restaurados durante un intento fallido 

static void revertir_des_suspension_parcial(t_proceso_km* proceso, t_list* huecos_para_rollback) {
    bool habia_segmentos_restaurados = list_size(huecos_para_rollback) > 0;

    while (list_size(huecos_para_rollback) > 0) {
        t_hueco_libre* hueco = list_remove(huecos_para_rollback, 0);
        list_add(lista_huecos_libres, hueco);
    }

    list_destroy(huecos_para_rollback);

    //mientras el proceso está suspendido la tabla estaba vacía, por lo que todos sus elementos pertenecen al intento actual
    list_clean_and_destroy_elements(proceso->tabla_segmentos, free);
    unir_huecos_contiguos();

    if (habia_segmentos_restaurados) {
        log_warning(
            logger,
            "## PID: %u - Se revirtió una des-suspensión incompleta",
            proceso->pid
        );
    }
}

void km_crear_proceso(uint32_t pid, char* path_relativo) {
    // Armar el path completo
    char* base = config_get_string_value(config, "SCRIPTS_BASEPATH");
    char path_completo[512];
    snprintf(path_completo, sizeof(path_completo), "%s/%s", base, path_relativo);

    // Abrir el archivo de instrucciones
    FILE* archivo = fopen(path_completo, "r");
    if (!archivo) {
        log_error(logger, "## No se pudo abrir archivo: %s", path_completo);
        return;
    }
    // Crear la entrada para este PID
    t_proceso_km* proceso = malloc(sizeof(t_proceso_km));
    proceso->pid           = pid;
    proceso->instrucciones = list_create();

    memset(&(proceso->registros), 0, sizeof(t_registros_cpu));
    proceso->tabla_segmentos = list_create();
    proceso->segmentos_en_swap = NULL;

    // Leer línea por línea
    char linea[256];
    while (fgets(linea, sizeof(linea), archivo)) {
        linea[strcspn(linea, "\n")] = '\0';  // sacar el \n
        list_add(proceso->instrucciones, strdup(linea));
    }
    fclose(archivo);

    pthread_mutex_lock(&mutex_procesos_km);
    list_add(lista_procesos_km, proceso);
    pthread_mutex_unlock(&mutex_procesos_km);

    log_info(logger, "## PID: %d - Proceso Creado", pid);
}

//Obtener la instruccion y devolverla
char* km_get_instruccion(uint32_t pid, uint32_t pc) {
    pthread_mutex_lock(&mutex_procesos_km);
    t_proceso_km* proceso = buscar_proceso(pid);

    if (!proceso || pc >= (uint32_t)list_size(proceso->instrucciones)) {
        pthread_mutex_unlock(&mutex_procesos_km);
        log_error(logger, "## PID: %d - Instruccion %d no encontrada", pid, pc);
        return NULL;
    }

    char* instruccion = list_get(proceso->instrucciones, pc);
    log_info(logger, "## PID: %d - Obtener instruccion: %d - Instruccion: %s", pid, pc, instruccion);
    pthread_mutex_unlock(&mutex_procesos_km);
    return instruccion;
}

bool km_obtener_contexto(uint32_t pid, t_registros_cpu* registros_destino, t_list** tabla_segmentos_destino) {

    if (registros_destino == NULL || tabla_segmentos_destino == NULL) {
        log_error(logger, "## PID: %u - No se pudo obtener el contexto: parámetros inválidos", pid);
        return false;
    }

    // Se inicializa la salida para evitar que el llamador reciba un puntero inválido.
    *tabla_segmentos_destino = NULL;

    pthread_mutex_lock(&mutex_procesos_km);

    t_proceso_km* proceso = buscar_proceso(pid);

    if (proceso == NULL) {
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - No se pudo obtener el contexto: proceso inexistente", pid);

        return false;
    }

    // Los registros no contienen punteros, por lo que pueden copiarse directamente.
    *registros_destino = proceso->registros;

    // Se crea una nueva lista para no exponer la tabla interna de Kernel Memory.
    t_list* copia_tabla_segmentos = list_create();

    for (int i = 0; i < list_size(proceso->tabla_segmentos); i++) {
        t_segmento* segmento_original = list_get(proceso->tabla_segmentos, i);

        t_segmento* segmento_copia = malloc(sizeof(t_segmento));

        if (segmento_copia == NULL) {
            list_destroy_and_destroy_elements(copia_tabla_segmentos, free);

            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - No se pudo reservar memoria para copiar el contexto", pid);

            return false;
        }

        segmento_copia->id = segmento_original->id;
        segmento_copia->base = segmento_original->base;
        segmento_copia->limite = segmento_original->limite;

        log_info(logger, "Segmento Cargado-  ID:%u BASE:%u LIMITE:%u",segmento_copia->id,segmento_copia->base,segmento_copia->limite);
    
        list_add(copia_tabla_segmentos, segmento_copia);
    }

    *tabla_segmentos_destino = copia_tabla_segmentos;

    log_info(logger,
    "PID %u tiene %d segmentos en Kernel Memory",
    pid,
    list_size(proceso->tabla_segmentos));

    pthread_mutex_unlock(&mutex_procesos_km);

    return true;
}

bool km_actualizar_registros(uint32_t pid, const t_registros_cpu* registros_nuevos) {
    if (registros_nuevos == NULL) {
        log_error(logger, "## PID: %u - No se pudo actualizar el contexto: registros inválidos", pid);
        return false;
    }

    pthread_mutex_lock(&mutex_procesos_km);

    t_proceso_km* proceso = buscar_proceso(pid);

    if (proceso == NULL) {
        pthread_mutex_unlock(&mutex_procesos_km);
        log_error(logger, "## PID: %u - No se pudo actualizar el contexto: proceso inexistente", pid);
        return false;
    }

    // Se reemplazan únicamente los registros
    proceso->registros = *registros_nuevos;

    pthread_mutex_unlock(&mutex_procesos_km);

    return true;
}

bool km_registrar_memory_stick(int fd_cliente, uint32_t tam_memoria, const char* puerto) {

    if (tam_memoria == 0 || puerto == NULL) {
        log_error(logger, "Datos inválidos al registrar Memory Stick");
        return false;
    }

    //Las estructuras se reservan antes de tomar los mutex para no mantener bloqueada la memoria durante una operación malloc()
    t_memory_stick* stick = calloc(1, sizeof(t_memory_stick));
    t_hueco_libre* hueco = malloc(sizeof(t_hueco_libre));

    if (stick == NULL || hueco == NULL) {
        free(stick);
        free(hueco);
        log_error(logger, "No se pudo reservar memoria para registrar el Memory Stick");
        return false;
    }

    stick->puerto = strdup(puerto);

    if (stick->puerto == NULL) {
        free(stick);
        free(hueco);
        log_error(logger, "No se pudo copiar el puerto del Memory Stick");
        return false;
    }

    if (pthread_mutex_init(&stick->mutex_socket, NULL) != 0) {
        free(stick->puerto);
        free(stick);
        free(hueco);
        log_error(logger, "No se pudo inicializar el mutex del Memory Stick");
        return false;
    }

    pthread_mutex_lock(&mutex_memoria_usuario);
    pthread_mutex_lock(&mutex_memory_sticks);

    uint32_t base_nueva = memoria_total;

    stick->fd = fd_cliente;
    stick->base_global = base_nueva;
    stick->tamanio = tam_memoria;
    stick->largo_puerto = strlen(stick->puerto) + 1;

    hueco->base = base_nueva;
    hueco->tamanio = tam_memoria;

    list_add(lista_memory_sticks, stick);
    list_add(lista_huecos_libres, hueco);

    memoria_total += tam_memoria;

    unir_huecos_contiguos();

    pthread_mutex_unlock(&mutex_memory_sticks);
    pthread_mutex_unlock(&mutex_memoria_usuario);

    log_info(logger, "Nuevo Memory Stick registrado - Base: %u - Tamaño: %u - Puerto: %s", base_nueva, tam_memoria, stick->puerto);

    return true;
}

bool km_desregistrar_memory_stick(int fd_cliente) {

    pthread_mutex_lock(&mutex_memory_sticks);

    int indice = -1;
    t_memory_stick* stick = NULL;

    for (int i = 0; i < list_size(lista_memory_sticks); i++) {
        t_memory_stick* actual =
            list_get(lista_memory_sticks, i);

        if (actual->fd == fd_cliente) {
            indice = i;
            stick = actual;
            break;
        }
    }

    if (indice == -1) {
        pthread_mutex_unlock(&mutex_memory_sticks);
        return false;
    }

    pthread_mutex_lock(&stick->mutex_socket);
    list_remove(lista_memory_sticks, indice);
    pthread_mutex_unlock(&mutex_memory_sticks);

    log_error(logger, "Memory Stick desconectada - FD: %d - Base: %u - Tamaño: %u", stick->fd, stick->base_global, stick->tamanio);

    close(stick->fd);

    pthread_mutex_unlock(&stick->mutex_socket);
    pthread_mutex_destroy(&stick->mutex_socket);

    free(stick->puerto);
    free(stick);

    return true;
}



uint32_t km_memoria_libre(void) {
    uint32_t total = 0;

    pthread_mutex_lock(&mutex_memoria_usuario);

    for (int i = 0; i < list_size(lista_huecos_libres); i++) {
        t_hueco_libre* hueco = list_get(lista_huecos_libres, i);
        total += hueco->tamanio;
    }

    pthread_mutex_unlock(&mutex_memoria_usuario);

    return total;
}

t_resultado_crear_segmento km_crear_segmento(uint32_t pid, uint32_t id_segmento, uint32_t tamanio) {
    uint32_t segment_max_size = config_get_int_value(config, "SEGMENT_MAX_SIZE");

    if (tamanio == 0 || tamanio > segment_max_size) { 
        log_error(logger, "## PID: %u - No se pudo crear segmento %u - Tamaño inválido: %u", pid, id_segmento, tamanio);

        //El pedido es inválido
        return KM_SEGMENTO_ERROR; 
    }

    pthread_mutex_lock(&mutex_procesos_km);
    pthread_mutex_lock(&mutex_memoria_usuario);

    t_proceso_km* proceso = buscar_proceso(pid);

    if (proceso == NULL) { 
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - No existe el proceso", pid);

        //No se puede crear un segmento para un proceso inexistente.
        return KM_SEGMENTO_ERROR; 
    }

    if (proceso_ya_tiene_segmento(proceso, id_segmento)) { 
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - Ya existe el segmento %u", pid, id_segmento);

        //Un proceso no puede tener dos segmentos con el mismo identificador.
        return KM_SEGMENTO_ERROR;
    }

    int indice_hueco = buscar_indice_hueco(tamanio);

    if (indice_hueco == -1) { //No hay espacio debido a: 1. Fragmentación Ext. o 2.No hay espacio :b
        uint32_t memoria_libre = calcular_memoria_libre_sin_lock();

        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        if (memoria_libre >= tamanio) {//Hay suficiente memoria, pero repartida entre varios huecos no contiguos.
            log_warning(logger, "## PID: %u - [COMPACTACION] Segmento %u requiere compactación - Pedido: %u - Libre total: %u (fragmentado)", pid, id_segmento, tamanio, memoria_libre);
            return KM_SEGMENTO_REQUIERE_COMPACTACION;
        }

        // La suma de todos los huecos tampoco alcanza.
        log_warning(logger, "## PID: %u - No hay hueco contiguo para segmento %u - Tamaño: %u", pid, id_segmento, tamanio);

        return KM_SEGMENTO_SIN_ESPACIO;
    }

    t_hueco_libre* hueco = list_get(lista_huecos_libres, indice_hueco);

    t_segmento* segmento = malloc(sizeof(t_segmento));
    segmento->id = id_segmento;
    segmento->base = hueco->base;
    segmento->limite = tamanio;

    list_add(proceso->tabla_segmentos, segmento);

    hueco->base += tamanio;
    hueco->tamanio -= tamanio;

    if (hueco->tamanio == 0) {
        list_remove(lista_huecos_libres, indice_hueco);
        free(hueco);
    }

    pthread_mutex_unlock(&mutex_memoria_usuario);
    pthread_mutex_unlock(&mutex_procesos_km);

    log_info(logger, "## PID: %u - Segmento Creado %u - Tamaño: %u", pid, id_segmento, tamanio);

    // El segmento fue creado correctamente en un hueco contiguo.
    return KM_SEGMENTO_CREADO;
}

bool km_compactar(t_mover_rango_fisico mover_rango) {
    pthread_mutex_lock(&mutex_procesos_km);
    pthread_mutex_lock(&mutex_memoria_usuario);
    log_warning(logger, "[COMPACTACION] Inicio");

    t_list* segmentos_ordenados = list_create();

    for (int i = 0; i < list_size(lista_procesos_km); i++) {
        t_proceso_km* proceso = list_get(lista_procesos_km, i);

        for (int j = 0; j < list_size(proceso->tabla_segmentos); j++) {
            t_segmento* segmento = list_get(proceso->tabla_segmentos, j);

            list_add(segmentos_ordenados, segmento);
        }
    }

    //Ordena los segmentos segun su base
    list_sort(segmentos_ordenados, segmento_tiene_menor_base);

    uint32_t proxima_base = 0;

    for (int i = 0; i < list_size(segmentos_ordenados); i++) {
        t_segmento* segmento = list_get(segmentos_ordenados, i);

        uint32_t base_anterior = segmento->base;
        uint32_t base_nueva = proxima_base;

        if (base_anterior != base_nueva) {
            if (mover_rango == NULL) {
                log_warning(logger, "No se puede compactar: falta integrar el movimiento físico de Memory Stick");

                list_destroy(segmentos_ordenados);

                pthread_mutex_unlock(&mutex_memoria_usuario);
                pthread_mutex_unlock(&mutex_procesos_km);

                return false;
            }

            bool movimiento_correcto = mover_rango(base_anterior, base_nueva, segmento->limite);

            if (!movimiento_correcto) {
                log_error(logger, "Error moviendo segmento desde %u hasta %u - Tamaño: %u", base_anterior, base_nueva, segmento->limite);

                list_destroy(segmentos_ordenados);

                pthread_mutex_unlock(&mutex_memoria_usuario);
                pthread_mutex_unlock(&mutex_procesos_km);

                return false;
            }

            segmento->base = base_nueva;
        }

        proxima_base += segmento->limite;
    }
    

    list_clean_and_destroy_elements(lista_huecos_libres, free);

    if (proxima_base < memoria_total) {
        t_hueco_libre* hueco_final = malloc(sizeof(t_hueco_libre));

        hueco_final->base = proxima_base;
        hueco_final->tamanio = memoria_total - proxima_base;

        list_add(lista_huecos_libres, hueco_final);
    }

    list_destroy(segmentos_ordenados);

    uint32_t delay_compactacion =
        config_get_int_value(config, "COMPACTION_DELAY");

    usleep(delay_compactacion * 1000);

    pthread_mutex_unlock(&mutex_memoria_usuario);
    pthread_mutex_unlock(&mutex_procesos_km);

    log_info(logger, "Compactación finalizada - Próxima dirección libre: %u", proxima_base);

    return true;
}

bool km_eliminar_segmento(uint32_t pid, uint32_t id_segmento) {
    pthread_mutex_lock(&mutex_procesos_km);
    pthread_mutex_lock(&mutex_memoria_usuario);

    t_proceso_km* proceso = buscar_proceso(pid);

    if (proceso == NULL) {
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - No existe el proceso", pid);
        return false;
    }

    int indice_segmento = -1;
    t_segmento* segmento = NULL;

    for (int i = 0; i < list_size(proceso->tabla_segmentos); i++) {
        t_segmento* actual = list_get(proceso->tabla_segmentos, i);

        if (actual->id == id_segmento) {
            indice_segmento = i;
            segmento = actual;
            break;
        }
    }

    if (indice_segmento == -1) {
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - No existe el segmento %u", pid, id_segmento);
        return false;
    }

    t_hueco_libre* nuevo_hueco = malloc(sizeof(t_hueco_libre));
    nuevo_hueco->base = segmento->base;
    nuevo_hueco->tamanio = segmento->limite;

    list_add(lista_huecos_libres, nuevo_hueco);

    list_remove(proceso->tabla_segmentos, indice_segmento);
    free(segmento);

    unir_huecos_contiguos();

    pthread_mutex_unlock(&mutex_memoria_usuario);
    pthread_mutex_unlock(&mutex_procesos_km);

    log_info(logger, "## PID: %u - Segmento Eliminado %u", pid, id_segmento);

    return true;
}

bool km_finalizar_proceso(uint32_t pid) {
    pthread_mutex_lock(&mutex_procesos_km);
    pthread_mutex_lock(&mutex_memoria_usuario);

    int indice_proceso = -1;
    t_proceso_km* proceso = NULL;

    // Se busca el proceso y su posición dentro de la lista.
    for (int i = 0; i < list_size(lista_procesos_km); i++) {
        t_proceso_km* proceso_actual = list_get(lista_procesos_km, i);

        if (proceso_actual->pid == pid) {
            indice_proceso = i;
            proceso = proceso_actual;
            break;
        }
    }

    if (proceso == NULL) {
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);
        log_error(logger, "## PID: %u - No se pudo finalizar: proceso inexistente", pid);
        return false;
    }

    /*
     * Los huecos se preparan antes de modificar las estructuras globales.
     * De esta forma, si falla una reserva, el proceso permanece intacto.
     */
    t_list* huecos_nuevos = list_create();
    uint32_t memoria_liberada = 0;

    for (int i = 0; i < list_size(proceso->tabla_segmentos); i++) {
        t_segmento* segmento = list_get(proceso->tabla_segmentos, i);

        t_hueco_libre* hueco = malloc(sizeof(t_hueco_libre));

        if (hueco == NULL) {
            list_destroy_and_destroy_elements(huecos_nuevos, free);

            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - No se pudo reservar memoria para liberar sus segmentos", pid);
            return false;
        }

        hueco->base = segmento->base;
        hueco->tamanio = segmento->limite;

        memoria_liberada += segmento->limite;

        list_add(huecos_nuevos, hueco);
    }

    // Los espacios ocupados por los segmentos vuelven a estar disponibles.
    while (list_size(huecos_nuevos) > 0) {
        t_hueco_libre* hueco = list_remove(huecos_nuevos, 0);
        list_add(lista_huecos_libres, hueco);
    }

    list_destroy(huecos_nuevos);

    //Si el proceso termina mientras está suspendido, sus bloques deben volver a quedar disponibles en SWAP
    if (proceso->segmentos_en_swap != NULL) {
        pthread_mutex_lock(&mutex_swap);

        liberar_segmentos_swap(proceso->segmentos_en_swap);
        proceso->segmentos_en_swap = NULL;

        pthread_mutex_unlock(&mutex_swap);
    }

    list_remove(lista_procesos_km, indice_proceso); // El proceso deja de formar parte de Kernel Memory

    list_destroy_and_destroy_elements(proceso->tabla_segmentos, free); // Se eliminan todos los segmentos del proceso
    
    list_destroy_and_destroy_elements(proceso->instrucciones, free);// Se eliminan todas las instrucciones que se habian leido del txt

    free(proceso);

    unir_huecos_contiguos();//Se consolidan los espacios liberados que sean contiguos.

    pthread_mutex_unlock(&mutex_memoria_usuario);
    pthread_mutex_unlock(&mutex_procesos_km);

    log_info(logger, "## PID: %u - Proceso finalizado - Memoria liberada: %u bytes", pid, memoria_liberada);

    return true;
}


static t_memory_stick* buscar_stick_y_bloquear(uint32_t direccion_fisica) {
    pthread_mutex_lock(&mutex_memory_sticks);

    for (int i = 0; i < list_size(lista_memory_sticks); i++) {
        t_memory_stick* stick = list_get(lista_memory_sticks, i);

        uint64_t inicio = stick->base_global;
        uint64_t fin = inicio + stick->tamanio;

        if ((uint64_t) direccion_fisica >= inicio && (uint64_t) direccion_fisica < fin) {
            //Se bloquea el socket antes de liberar la lista para impedir que otra petición utilice la misma conexión
            pthread_mutex_lock(&stick->mutex_socket);
            pthread_mutex_unlock(&mutex_memory_sticks);
            return stick;
        }
    }

    pthread_mutex_unlock(&mutex_memory_sticks);
    return NULL;
}

static bool leer_fragmento_stick(t_memory_stick* stick, uint32_t direccion_local, uint32_t tamanio, void* destino) {
    t_paquete* solicitud = paquete_create(MSG_MS_LEER_DATOS);

    buffer_add_uint32(solicitud->buffer, direccion_local);
    buffer_add_uint32(solicitud->buffer, tamanio);

    paquete_enviar(solicitud, stick->fd);
    paquete_destroy(solicitud);

    t_paquete* respuesta = paquete_recibir(stick->fd);

    pthread_mutex_unlock(&stick->mutex_socket);

    if (respuesta == NULL || respuesta->codigo_operacion != MSG_OK || respuesta->buffer == NULL || respuesta->buffer->size < sizeof(uint32_t)) {
        if (respuesta != NULL) {
            paquete_destroy(respuesta);
        }
        return false;
    }

    uint32_t tamanio_recibido = buffer_read_uint32(respuesta->buffer);
    uint32_t bytes_disponibles = respuesta->buffer->size - respuesta->buffer->offset;

    if (tamanio_recibido != tamanio || bytes_disponibles < tamanio_recibido) {
        paquete_destroy(respuesta);
        return false;
    }

    if (tamanio_recibido > 0) buffer_read(respuesta->buffer, destino, tamanio_recibido);

    paquete_destroy(respuesta);
    return true;
}

static bool escribir_fragmento_stick(t_memory_stick* stick, uint32_t direccion_local, uint32_t tamanio, const void* contenido) {
    t_paquete* solicitud = paquete_create(MSG_MS_ESCRIBIR_DATOS);

    buffer_add_uint32(solicitud->buffer, direccion_local);
    buffer_add_uint32(solicitud->buffer, tamanio);

    if (tamanio > 0) {
        buffer_add(solicitud->buffer, (void*) contenido, tamanio);
    }

    paquete_enviar(solicitud, stick->fd);
    paquete_destroy(solicitud);

    t_paquete* respuesta = paquete_recibir(stick->fd);

    pthread_mutex_unlock(&stick->mutex_socket);

    if (respuesta == NULL) return false;

    bool escritura_correcta = respuesta->codigo_operacion == MSG_OK;

    paquete_destroy(respuesta);
    return escritura_correcta;
}

bool km_leer_fisica(uint32_t direccion_fisica, uint32_t tamanio, void* destino) {
    if (tamanio == 0) return true;
    if (destino == NULL) return false;

    uint32_t bytes_leidos = 0;

    while (bytes_leidos < tamanio) {
        uint32_t direccion_actual =
            direccion_fisica + bytes_leidos;

        t_memory_stick* stick =
            buscar_stick_y_bloquear(direccion_actual);

        if (stick == NULL) {
            log_error(logger, "No existe un Memory Stick para la dirección física %u", direccion_actual);
            return false;
        }

        uint32_t direccion_local = direccion_actual - stick->base_global;
        uint32_t espacio_en_stick = stick->tamanio - direccion_local;
        uint32_t bytes_pendientes = tamanio - bytes_leidos;
        uint32_t tamanio_fragmento = bytes_pendientes < espacio_en_stick ? bytes_pendientes : espacio_en_stick;

        bool lectura_correcta = leer_fragmento_stick(stick, direccion_local, tamanio_fragmento, (char*) destino + bytes_leidos);

        if (!lectura_correcta) {
            log_error(logger, "Error leyendo Memory Stick - Dirección física: %u - Tamaño: %u", direccion_actual, tamanio_fragmento);
            return false;
        }

        bytes_leidos += tamanio_fragmento;
    }

    return true;
}

bool km_escribir_fisica(uint32_t direccion_fisica, uint32_t tamanio, const void* contenido) {
    if (tamanio == 0) return true;
    if (contenido == NULL) return false;

    uint32_t bytes_escritos = 0;

    while (bytes_escritos < tamanio) {
        uint32_t direccion_actual = direccion_fisica + bytes_escritos;

        t_memory_stick* stick = buscar_stick_y_bloquear(direccion_actual);

        if (stick == NULL) {
            log_error(logger, "No existe un Memory Stick para la dirección física %u", direccion_actual);
            return false;
        }

        uint32_t direccion_local = direccion_actual - stick->base_global;
        uint32_t espacio_en_stick = stick->tamanio - direccion_local;
        uint32_t bytes_pendientes = tamanio - bytes_escritos;
        uint32_t tamanio_fragmento = bytes_pendientes < espacio_en_stick ? bytes_pendientes : espacio_en_stick;

        bool escritura_correcta = escribir_fragmento_stick(stick, direccion_local, tamanio_fragmento, (const char*) contenido + bytes_escritos);

        if (!escritura_correcta) {
            log_error(logger, "Error escribiendo Memory Stick - Dirección física: %u - Tamaño: %u", direccion_actual, tamanio_fragmento);
            return false;
        }

        bytes_escritos += tamanio_fragmento;
    }

    return true;
}

bool km_mover_rango_fisico(uint32_t direccion_origen, uint32_t direccion_destino, uint32_t tamanio) {
    if (tamanio == 0 || direccion_origen == direccion_destino) {
        return true;
    }

    void* contenido = malloc(tamanio);

    if (contenido == NULL) {
        log_error(logger, "No se pudo reservar memoria para mover %u bytes", tamanio);
        return false;
    }

    bool lectura_correcta = km_leer_fisica(direccion_origen, tamanio, contenido);

    if (!lectura_correcta) {
        free(contenido);
        return false;
    }

    bool escritura_correcta = km_escribir_fisica(direccion_destino, tamanio, contenido);

    free(contenido);

    return escritura_correcta;
}

//busca segmento por su identificador dentr de la tabla de segmentos de un proceso
static t_segmento* buscar_segmento_por_id(t_proceso_km* proceso, uint32_t id_segmento) {
    if (proceso == NULL) return NULL;

    for (int i = 0; i < list_size(proceso->tabla_segmentos); i++) {
        t_segmento* segmento =
            list_get(proceso->tabla_segmentos, i);

        if (segmento->id == id_segmento) return segmento;
    }
    return NULL;
}

//traduce dirección lógica perteneciente a un proceso a una dirección física global
static bool traducir_direccion_logica_sin_lock(uint32_t pid, uint32_t direccion_logica, uint32_t tamanio, uint32_t* direccion_fisica) {
//supone que mutex_procesos_km y mutex_memoria_usuario ya están bloqueados, por eso es sin lock

    if (direccion_fisica == NULL) {
        log_error(logger, "## PID: %u - No se pudo traducir la dirección: salida inválida", pid);
        return false;
    }

    uint32_t tamanio_maximo_segmento = config_get_int_value(config, "SEGMENT_MAX_SIZE");

    if (tamanio_maximo_segmento == 0) { //No pude ser cero
        log_error(logger, "SEGMENT_MAX_SIZE no puede ser cero");
        return false;
    }

    uint32_t id_segmento = direccion_logica / tamanio_maximo_segmento;
    uint32_t desplazamiento = direccion_logica % tamanio_maximo_segmento;

    t_proceso_km* proceso = buscar_proceso(pid);

    if (proceso == NULL) {
        log_error(logger, "## PID: %u - No existe el proceso para traducir la dirección", pid);
        return false;
    }

    t_segmento* segmento = buscar_segmento_por_id(proceso, id_segmento);

    if (segmento == NULL) {
        log_error(logger, "## PID: %u - No existe el segmento %u", pid, id_segmento);
        return false;
    }

    uint64_t fin_operacion = (uint64_t) desplazamiento + tamanio;

    if (fin_operacion > segmento->limite) {//Si la operación supera el límite de segmento, el acceso prodce un segmentation fault
        log_error(logger, "## PID: %u - SEG_FAULT - Segmento: %u - Desplazamiento: %u - Tamaño: %u - Límite: %u",
            pid, id_segmento, desplazamiento, tamanio,segmento->limite);

        return false;
    }

    *direccion_fisica = segmento->base + desplazamiento;
    return true;
}

bool km_leer_datos(uint32_t pid, uint32_t direccion_logica, uint32_t tamanio, void* destino) {
    if (destino == NULL && tamanio > 0) {
        log_error(logger, "## PID: %u - Buffer de destino inválido para lectura", pid);
        return false;
    }

    pthread_mutex_lock(&mutex_procesos_km);
    pthread_mutex_lock(&mutex_memoria_usuario);

    uint32_t direccion_fisica = 0;

    bool traduccion_correcta = traducir_direccion_logica_sin_lock(pid, direccion_logica, tamanio, &direccion_fisica);

    if (!traduccion_correcta) {
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);
        return false;
    }

    // Los mutex todavía están bloqueados durante la lectura para evitar que una compactación cambie la base física del segmento
    bool lectura_correcta = km_leer_fisica(direccion_fisica, tamanio, destino);

    pthread_mutex_unlock(&mutex_memoria_usuario);
    pthread_mutex_unlock(&mutex_procesos_km);

    if (!lectura_correcta) {
        log_error(logger, "## PID: %u - Error leyendo la dirección física %u", pid, direccion_fisica);
        return false;
    }

    log_info(logger, "## PID: %u - Lectura - Dir. Física: %u - Tamaño: %u", pid, direccion_fisica, tamanio);

    return true;
}

bool km_escribir_datos(uint32_t pid, uint32_t direccion_logica, uint32_t tamanio, const void* contenido) {

    if (contenido == NULL && tamanio > 0) {
        log_error(logger, "## PID: %u - Contenido inválido para escritura", pid);
        return false;
    }

    pthread_mutex_lock(&mutex_procesos_km);
    pthread_mutex_lock(&mutex_memoria_usuario);

    uint32_t direccion_fisica = 0;

    bool traduccion_correcta =
        traducir_direccion_logica_sin_lock(pid, direccion_logica, tamanio, &direccion_fisica);

    if (!traduccion_correcta) {
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);
        return false;
    }

    bool escritura_correcta = km_escribir_fisica(direccion_fisica, tamanio, contenido);

    pthread_mutex_unlock(&mutex_memoria_usuario);
    pthread_mutex_unlock(&mutex_procesos_km);

    if (!escritura_correcta) {
        log_error(logger, "## PID: %u - Error escribiendo la dirección física %u", pid, direccion_fisica);
        return false;
    }

    log_info(logger, "## PID: %u - Escritura - Dir. Física: %u - Tamaño: %u", pid, direccion_fisica, tamanio);

    return true;
}

// Inicializo el bitmap del SWAP cuando se conecta
void km_registrar_swap(int fd, uint32_t block_sz, uint32_t file_sz) {
    if (fd < 0 || block_sz == 0 || file_sz == 0 || file_sz % block_sz != 0) {
        log_error(logger, "[SWAP] Configuración inválida - Block: %u - File: %u", block_sz, file_sz);
        return;
    }

    uint32_t cantidad_bloques = file_sz / block_sz;
    uint8_t* nuevo_bitmap = calloc(cantidad_bloques, sizeof(uint8_t));

    if (nuevo_bitmap == NULL) {
        log_error(logger, "[SWAP] No se pudo crear el bitmap de bloques");
        return;
    }

    pthread_mutex_lock(&mutex_swap);

    free(bitmap_swap);

    fd_swap = fd;
    swap_block_size = block_sz;
    swap_file_size = file_sz;
    cantidad_bloques_swap = cantidad_bloques;
    bitmap_swap = nuevo_bitmap;

    pthread_mutex_unlock(&mutex_swap);

    log_info(logger, "## SWAP registrado - Bloques: %u - Tamaño bloque: %u", cantidad_bloques_swap, swap_block_size);
}

// Busca un bloque libre en el SWAP y lo marca como ocupado
static int buscar_bloque_swap_libre() {
    for (uint32_t i = 0; i < cantidad_bloques_swap; i++) {
        if (bitmap_swap[i] == 0) {
            bitmap_swap[i] = 1;
            return (int)i;
        }
    }
    return -1;
}

static uint32_t calcular_bloques_necesarios(uint32_t tamanio) {
    return (tamanio + swap_block_size - 1) / swap_block_size;
}

static void liberar_bloques_segmento_swap(t_segmento_swap* segmento_swap) {
    for (uint32_t i = 0; i < segmento_swap->cantidad_bloques; i++) {
        bitmap_swap[segmento_swap->bloques_swap[i]] = 0;
    }
}

static void destruir_segmento_swap(void* elemento) {
    t_segmento_swap* segmento_swap = elemento;

    if (segmento_swap == NULL) return;

    free(segmento_swap->bloques_swap);
    free(segmento_swap);
}

static void liberar_segmentos_swap(t_list* segmentos_swap) {
    if (segmentos_swap == NULL) return;

    for (int i = 0; i < list_size(segmentos_swap); i++) {
        t_segmento_swap* segmento_swap = list_get(segmentos_swap, i);
        liberar_bloques_segmento_swap(segmento_swap);
    }

    list_destroy_and_destroy_elements(segmentos_swap, destruir_segmento_swap);
}

static bool escribir_bloque_swap(uint32_t numero_bloque, const void* contenido) {
    t_paquete* solicitud = paquete_create(MSG_MS_ESCRIBIR_DATOS);
    buffer_add_uint32(solicitud->buffer, numero_bloque);
    buffer_add(solicitud->buffer, (void*)contenido, swap_block_size);

    paquete_enviar(solicitud, fd_swap);
    paquete_destroy(solicitud);

    t_paquete* respuesta = paquete_recibir(fd_swap);
    bool escritura_correcta = respuesta != NULL && respuesta->codigo_operacion == MSG_OK;

    if (respuesta != NULL) paquete_destroy(respuesta);

    return escritura_correcta;
}

static bool leer_bloque_swap(uint32_t numero_bloque, void* destino) {
    t_paquete* solicitud = paquete_create(MSG_MS_LEER_DATOS);
    buffer_add_uint32(solicitud->buffer, numero_bloque);

    paquete_enviar(solicitud, fd_swap);
    paquete_destroy(solicitud);

    t_paquete* respuesta = paquete_recibir(fd_swap);

    if (respuesta == NULL || respuesta->codigo_operacion != MSG_OK ||
        respuesta->buffer == NULL ||
        respuesta->buffer->size - respuesta->buffer->offset < swap_block_size) {

        if (respuesta != NULL) paquete_destroy(respuesta);
        return false;
    }

    buffer_read(respuesta->buffer, destino, swap_block_size);
    paquete_destroy(respuesta);

    return true;
}

bool km_suspender_proceso(uint32_t pid) {
    pthread_mutex_lock(&mutex_procesos_km);
    pthread_mutex_lock(&mutex_memoria_usuario);
    pthread_mutex_lock(&mutex_swap);

    t_proceso_km* proceso = buscar_proceso(pid);

    if (proceso == NULL) {
        pthread_mutex_unlock(&mutex_swap);
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - No existe el proceso a suspender", pid);
        return false;
    }

    if (proceso->segmentos_en_swap != NULL) {
        pthread_mutex_unlock(&mutex_swap);
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_warning(logger, "[SWAP] PID: %u - Ya estaba suspendido, se ignora el pedido duplicado", pid);
        return false;
    }

    if (fd_swap < 0 || bitmap_swap == NULL || swap_block_size == 0) {
        pthread_mutex_unlock(&mutex_swap);
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - SWAP no está disponible", pid);
        return false;
    }

    // Para cada segmento: leer contenido, mandarlo al SWAP y preparar la liberación de memoria física
    t_list* segmentos_swap = list_create();
    t_list* huecos_liberados = list_create();
    t_list* tabla_segmentos_vacia = list_create();

    if (segmentos_swap == NULL || huecos_liberados == NULL || tabla_segmentos_vacia == NULL) {
        if (segmentos_swap != NULL) list_destroy(segmentos_swap);
        if (huecos_liberados != NULL) list_destroy(huecos_liberados);
        if (tabla_segmentos_vacia != NULL) list_destroy(tabla_segmentos_vacia);

        pthread_mutex_unlock(&mutex_swap);
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - No se pudieron crear las estructuras para la suspensión", pid);
        return false;
    }

    for (int i = 0; i < list_size(proceso->tabla_segmentos); i++) {
        t_segmento* segmento = list_get(proceso->tabla_segmentos, i);

        t_segmento_swap* segmento_swap = calloc(1, sizeof(t_segmento_swap));
        t_hueco_libre* hueco = malloc(sizeof(t_hueco_libre));

        if (segmento_swap == NULL || hueco == NULL) {
            free(segmento_swap);
            free(hueco);

            liberar_segmentos_swap(segmentos_swap);
            list_destroy_and_destroy_elements(huecos_liberados, free);
            list_destroy(tabla_segmentos_vacia);

            pthread_mutex_unlock(&mutex_swap);
            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - No se pudo reservar memoria para suspender el proceso", pid);
            return false;
        }

        segmento_swap->id_segmento = segmento->id;
        segmento_swap->tamanio = segmento->limite;

        uint32_t bloques_necesarios = calcular_bloques_necesarios(segmento->limite);

        segmento_swap->bloques_swap = malloc(bloques_necesarios * sizeof(uint32_t));

        if (segmento_swap->bloques_swap == NULL) {
            free(hueco);
            destruir_segmento_swap(segmento_swap);

            liberar_segmentos_swap(segmentos_swap);
            list_destroy_and_destroy_elements(huecos_liberados, free);
            list_destroy(tabla_segmentos_vacia);

            pthread_mutex_unlock(&mutex_swap);
            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - No se pudo guardar la lista de bloques del segmento %u", pid, segmento->id);
            return false;
        }

        segmento_swap->cantidad_bloques = 0; //indica cuántos bloques deben liberarse si ocurre un error durante la copia

        uint32_t bytes_copiados = 0;
        bool segmento_guardado = true;

        for (uint32_t j = 0; j < bloques_necesarios; j++) {
            int nro_bloque = buscar_bloque_swap_libre();

            if (nro_bloque < 0) {
                log_error(logger, "## PID: %u - No hay bloques libres en SWAP", pid);
                segmento_guardado = false;
                break;
            }

            segmento_swap->bloques_swap[j] = (uint32_t)nro_bloque;
            segmento_swap->cantidad_bloques++;

            void* contenido_bloque = calloc(1, swap_block_size);

            if (contenido_bloque == NULL) {
                segmento_guardado = false;
                break;
            }

            uint32_t bytes_pendientes = segmento->limite - bytes_copiados;
            uint32_t bytes_del_bloque = bytes_pendientes < swap_block_size ? bytes_pendientes : swap_block_size;

            // Leer desde los Memory Sticks únicamente la parte correspondiente a este bloque
            bool lectura_correcta = km_leer_fisica(segmento->base + bytes_copiados, bytes_del_bloque, contenido_bloque);

            bool escritura_correcta = lectura_correcta && escribir_bloque_swap((uint32_t)nro_bloque, contenido_bloque);

            free(contenido_bloque);

            if (!escritura_correcta) {
                log_error(logger, "## PID: %u - Error escribiendo segmento %u en SWAP bloque %d", pid, segmento->id, nro_bloque);
                segmento_guardado = false;
                break;
            }

            log_info(logger,
                     "[SWAP] PID: %u - Segmento %u - Bloque %u/%u guardado en bloque SWAP %d",
                     pid, segmento->id, j + 1, bloques_necesarios, nro_bloque);

            bytes_copiados += bytes_del_bloque;
        }

        if (!segmento_guardado) {
            liberar_bloques_segmento_swap(segmento_swap);
            destruir_segmento_swap(segmento_swap);
            free(hueco);

            liberar_segmentos_swap(segmentos_swap);
            list_destroy_and_destroy_elements(huecos_liberados, free);
            list_destroy(tabla_segmentos_vacia);

            pthread_mutex_unlock(&mutex_swap);
            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - No se pudo completar la suspensión", pid);
            return false;
        }

        // Guarda la referencia del segmento y de todos sus bloques en SWAP
        list_add(segmentos_swap, segmento_swap);

        //El hueco se prepara después de copiar completamente el segmento.
        //Se incorpora a la memoria libre al finalizar el proceso
        hueco->base = segmento->base;
        hueco->tamanio = segmento->limite;
        list_add(huecos_liberados, hueco);

        log_info(logger, "## PID: %u - Segmento %u movido a SWAP en %u bloques", pid, segmento->id, segmento_swap->cantidad_bloques);
    }

    // Liberar la memoria física de todos los segmentos que fueron copiados correctamente
    while (list_size(huecos_liberados) > 0) {
        t_hueco_libre* hueco = list_remove(huecos_liberados, 0);
        list_add(lista_huecos_libres, hueco);
    }

    list_destroy(huecos_liberados);
    unir_huecos_contiguos();

    // Reemplazar la tabla de segmentos por una tabla vacía
    list_destroy_and_destroy_elements(proceso->tabla_segmentos, free);
    proceso->tabla_segmentos = tabla_segmentos_vacia;
    proceso->segmentos_en_swap = segmentos_swap;

    pthread_mutex_unlock(&mutex_swap);
    pthread_mutex_unlock(&mutex_memoria_usuario);
    pthread_mutex_unlock(&mutex_procesos_km);

    log_info(logger, "## PID: %u - Proceso Suspendido", pid);
    return true;
}

bool km_des_suspender_proceso(uint32_t pid) {
    pthread_mutex_lock(&mutex_procesos_km);
    pthread_mutex_lock(&mutex_memoria_usuario);
    pthread_mutex_lock(&mutex_swap);

    t_proceso_km* proceso = buscar_proceso(pid);

    if (proceso == NULL || proceso->segmentos_en_swap == NULL) {
        pthread_mutex_unlock(&mutex_swap);
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - No existe el proceso o no está suspendido", pid);
        return false;
    }

    if (fd_swap < 0 || bitmap_swap == NULL || swap_block_size == 0) {
        pthread_mutex_unlock(&mutex_swap);
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - SWAP no está disponible", pid);
        return false;
    }

    t_list* huecos_para_rollback = list_create();

    if (huecos_para_rollback == NULL) {
        pthread_mutex_unlock(&mutex_swap);
        pthread_mutex_unlock(&mutex_memoria_usuario);
        pthread_mutex_unlock(&mutex_procesos_km);

        log_error(logger, "## PID: %u - No se pudo preparar la des-suspensión", pid);
        return false;
    }

    for (int i = 0; i < list_size(proceso->segmentos_en_swap); i++) {
        t_segmento_swap* segmento_swap = list_get(proceso->segmentos_en_swap, i);

        // Buscar un hueco según BEST o WORST para restaurar este segmento
        int indice_hueco = buscar_indice_hueco(segmento_swap->tamanio);

        if (indice_hueco < 0) {
            revertir_des_suspension_parcial(proceso, huecos_para_rollback);

            pthread_mutex_unlock(&mutex_swap);
            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_warning(logger, "## PID: %u - Des-suspensión postergada por falta de espacio", pid);
            return false;
        }

        t_hueco_libre* hueco = list_get(lista_huecos_libres, indice_hueco);
        uint32_t base_nueva = hueco->base;

        // Reconstruir el contenido original del segmento con todos sus bloques
        void* contenido_segmento = malloc(segmento_swap->tamanio);

        if (contenido_segmento == NULL) {
            revertir_des_suspension_parcial(proceso, huecos_para_rollback);

            pthread_mutex_unlock(&mutex_swap);
            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - No se pudo reservar memoria para restaurar el segmento %u", pid, segmento_swap->id_segmento);
            return false;
        }

        uint32_t bytes_restaurados = 0;
        bool segmento_restaurado = true;

        for (uint32_t j = 0; j < segmento_swap->cantidad_bloques; j++) {
            void* contenido_bloque = malloc(swap_block_size);

            if (contenido_bloque == NULL) {
                segmento_restaurado = false;
                break;
            }

            uint32_t nro_bloque = segmento_swap->bloques_swap[j];

            log_info(logger, "[SWAP] PID: %u - Solicitando lectura del bloque %u", pid, nro_bloque);

            bool lectura_correcta =
                leer_bloque_swap(nro_bloque, contenido_bloque);

            if (!lectura_correcta) {
                free(contenido_bloque);
                segmento_restaurado = false;
                break;
            }

            uint32_t bytes_pendientes = segmento_swap->tamanio - bytes_restaurados;

            uint32_t bytes_del_bloque = bytes_pendientes < swap_block_size ? bytes_pendientes : swap_block_size;

            // Del último bloque se copian solamente los bytes que pertenecen al segmento
            memcpy((char*)contenido_segmento + bytes_restaurados, contenido_bloque, bytes_del_bloque);

            free(contenido_bloque);

            log_info(
                logger, "[SWAP] PID: %u - Segmento %u - Bloque %u/%u leído desde bloque SWAP %u", pid,
                segmento_swap->id_segmento, j + 1, segmento_swap->cantidad_bloques, nro_bloque);

            bytes_restaurados += bytes_del_bloque;
        }

        if (!segmento_restaurado) {
            free(contenido_segmento);
            revertir_des_suspension_parcial(proceso, huecos_para_rollback);

            pthread_mutex_unlock(&mutex_swap);
            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - Error leyendo el segmento %u desde SWAP", pid, segmento_swap->id_segmento);
            return false;
        }

        
        //Estas estructuras se reservan antes de modificar los huecos, así siempre es posible revertir el intento.
        t_segmento* segmento = malloc(sizeof(t_segmento));
        t_hueco_libre* hueco_rollback = malloc(sizeof(t_hueco_libre));

        if (segmento == NULL || hueco_rollback == NULL) {
            free(segmento);
            free(hueco_rollback);
            free(contenido_segmento);

            revertir_des_suspension_parcial(proceso, huecos_para_rollback);

            pthread_mutex_unlock(&mutex_swap);
            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - No se pudieron crear las estructuras del segmento %u", pid, segmento_swap->id_segmento);
            return false;
        }

        if (!km_escribir_fisica(base_nueva, segmento_swap->tamanio, contenido_segmento)) {

            free(segmento);
            free(hueco_rollback);
            free(contenido_segmento);

            revertir_des_suspension_parcial(proceso, huecos_para_rollback);

            pthread_mutex_unlock(&mutex_swap);
            pthread_mutex_unlock(&mutex_memoria_usuario);
            pthread_mutex_unlock(&mutex_procesos_km);

            log_error(logger, "## PID: %u - Error restaurando el segmento %u desde SWAP", pid, segmento_swap->id_segmento);
            return false;
        }

        free(contenido_segmento);

        // Registrar la región ocupada para poder devolverla a la lista de huecos si otro segmento falla posteriormente
        hueco_rollback->base = base_nueva;
        hueco_rollback->tamanio = segmento_swap->tamanio;
        list_add(huecos_para_rollback, hueco_rollback);

        // Actualizar el hueco utilizado por el segmento
        hueco->base += segmento_swap->tamanio;
        hueco->tamanio -= segmento_swap->tamanio;

        if (hueco->tamanio == 0) {
            list_remove(lista_huecos_libres, indice_hueco);
            free(hueco);
        }

        segmento->id = segmento_swap->id_segmento;
        segmento->base = base_nueva;
        segmento->limite = segmento_swap->tamanio;

        list_add(proceso->tabla_segmentos, segmento);

        log_info(logger, "## PID: %u - Segmento %u restaurado desde SWAP", pid, segmento_swap->id_segmento);
    }

    
    // Todos los segmentos fueron restaurados. Los huecos de rollback ya no son necesarios porque la des-suspensión se confirma
    list_destroy_and_destroy_elements(huecos_para_rollback, free);

    // Los bloques se liberan únicamente después de restaurar correctamente todos los segmentos
    liberar_segmentos_swap(proceso->segmentos_en_swap);
    proceso->segmentos_en_swap = NULL;

    pthread_mutex_unlock(&mutex_swap);
    pthread_mutex_unlock(&mutex_memoria_usuario);
    pthread_mutex_unlock(&mutex_procesos_km);

    log_info(logger, "## PID: %u - Proceso Des-suspendido", pid);
    return true;
}
