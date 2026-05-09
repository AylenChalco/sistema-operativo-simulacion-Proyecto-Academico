#include "instrucciones_km.h"

t_list*         lista_procesos_km;
pthread_mutex_t mutex_procesos_km = PTHREAD_MUTEX_INITIALIZER;

void km_init() {
    lista_procesos_km = list_create();
}

static bool _match_pid;  // variable auxiliar para el pid a buscar
// Busco un proceso por PID — uso interno
static bool _match_proceso(void* e) {
    return ((t_proceso_km*)e)->pid == _match_pid;
}

static t_proceso_km* buscar_proceso(uint32_t pid) {
    _match_pid = pid;
    return list_find(lista_procesos_km, _match_proceso);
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