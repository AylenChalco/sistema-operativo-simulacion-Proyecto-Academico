#include "kernel_scheduler.h"
#include "planificador.h"
#include "conexiones_ks.h"
#include "mutex.h"

//#include "conexiones_ks.c" //Ya se está incluyendo en kernel_scheduler.h con #include "conexiones_ks.h"


t_log*    logger;
t_config* config;
int       fd_kernel_memory;

int main(int argc, char* argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s [Archivo Config] [Path Proceso Inicial]\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    char* config_path     = argv[1];
    char* proceso_inicial = argv[2];

    // --- CONFIG ---
    config = config_create(config_path);
    if (!config) {
        fprintf(stderr, "Error al leer config\n");
        exit(EXIT_FAILURE);
    }

    char*  log_level_str    = config_get_string_value(config, "LOG_LEVEL");
    char*  ip_memory        = config_get_string_value(config, "IP_KERNEL_MEMORY");
    char*  puerto_memory    = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");
    char*  puerto_escucha   = config_get_string_value(config, "PUERTO_ESCUCHA");       
    int    quantum          = config_get_int_value(config,    "RR_QUANTUM");
    char*  algoritmo_str    = config_get_string_value(config, "PLANIFICATION_ALGORITHM");
    char** algoritmos_colas = NULL;
    //Si PLANIFICATION_ALGORITHM = CMN, tendra cola de algorimos.
    //Si PLANIFICATION_ALGORITHM = RR o FIFO, algoritmos_colas = NULL.
    if (strcmp(algoritmo_str, "CMN") == 0) {
        algoritmos_colas = config_get_array_value(config, "QUEUES_ALGORITHMS");
    }       
    suspension_timeout      = config_get_int_value(config,    "SUSPENSION_TIMEOUT");
    queue_preemption        = strcmp(config_get_string_value(config, "QUEUE_PREEMPTION"), "TRUE") == 0;
    // --- LOGGER ---
    logger = log_create("kernel_scheduler.log", "KERNEL_SCHEDULER", true,
                        log_level_from_string(log_level_str));
    if (!logger) {
        fprintf(stderr, "Error al crear logger\n");
        config_destroy(config);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "## Kernel Scheduler iniciando...");
    log_info(logger, "## Proceso inicial: %s", proceso_inicial);

    // --- LISTAS ---
    conexiones_init();
    mutex_init();

    // --- PLANIFICADOR --- 
    int num_colas = 0;
    //En caso que sea CMN, se contara los algoritmos
    if (algoritmos_colas != NULL) {
    while (algoritmos_colas[num_colas] != NULL)
        num_colas++;
    }

    t_algoritmo algoritmo;
    if (strcmp(algoritmo_str, "FIFO") == 0)    algoritmo = FIFO;
    else if (strcmp(algoritmo_str, "RR") == 0) algoritmo = RR;
    else                                        algoritmo = CMN;

    planificador_init(algoritmo, quantum, num_colas, algoritmos_colas);
    if (algoritmos_colas != NULL) {string_array_destroy(algoritmos_colas);}

    pthread_t th_largo, th_corto, th_mediano;
    pthread_create(&th_largo,   NULL, hilo_largo_plazo,  NULL);
    pthread_create(&th_corto,   NULL, hilo_corto_plazo,  NULL);
    pthread_create(&th_mediano, NULL, hilo_mediano_plazo, NULL);
    pthread_detach(th_largo);
    pthread_detach(th_corto);
    pthread_detach(th_mediano);

    // --- CONEXION A KERNEL MEMORY ---
    fd_kernel_memory = crear_conexion(ip_memory, puerto_memory);
    if (fd_kernel_memory < 0) {
        log_error(logger, "No se pudo conectar a Kernel Memory en %s:%s", ip_memory, puerto_memory);
        goto cleanup;
    }
    t_msg_tipo hs = MSG_HANDSHAKE_KERNEL_SCHEDULER;
    send(fd_kernel_memory, &hs, sizeof(t_msg_tipo), 0);
    t_msg_tipo respuesta_km;
    recv(fd_kernel_memory, &respuesta_km, sizeof(t_msg_tipo), MSG_WAITALL);
    if (respuesta_km == MSG_HANDSHAKE_KM || respuesta_km == MSG_OK) {
        log_info(logger, "## Conectado a Kernel Memory");
     }else {
        log_error(logger, "## KM rechazó la conexión");
        goto cleanup;
    }
    pthread_t th_km;
    pthread_create(&th_km, NULL, atender_km, NULL);
    pthread_detach(th_km);

    // --- SERVIDOR PARA CPUs e IOs ---
    int fd_servidor = iniciar_servidor(puerto_escucha);
    if (fd_servidor < 0) {
        log_error(logger, "No se pudo iniciar servidor en puerto %s", puerto_escucha);
        goto cleanup;
    }
    log_info(logger, "## Servidor escuchando en puerto %s", puerto_escucha);

    // --- CREAR PROCESO INICIAL (PID 0) ---
        t_proceso* inicial = proceso_crear(0, proceso_inicial);  // prioridad 0 (max)
        log_info(logger, "## (%d) Se crea el proceso inicial - Path: %s", inicial->pid, proceso_inicial);

        // Avisar a KM
        t_paquete* p_km = paquete_create(MSG_CREAR_PROCESO);
        buffer_add_uint32(p_km->buffer, inicial->pid);
        buffer_add_string(p_km->buffer, inicial->path);
        paquete_enviar(p_km, fd_kernel_memory);
        paquete_destroy(p_km);
        log_info(logger, "## Aviso a KM enviado");

        // Meter en NEW
        pthread_mutex_lock(&mutex_new);
        queue_push(cola_new, inicial);
        pthread_mutex_unlock(&mutex_new);

        pthread_mutex_lock(&mutex_cond_new);
        pthread_cond_signal(&cond_new);
        pthread_mutex_unlock(&mutex_cond_new);

        // --- LOOP PRINCIPAL ---
    while (1) {
        int fd_cliente = aceptar_conexion(fd_servidor);
        if (fd_cliente < 0) continue;

        int* fd_ptr = malloc(sizeof(int));
        *fd_ptr = fd_cliente;

        pthread_t hilo;
        pthread_create(&hilo, NULL, atender_conexion, fd_ptr);
        pthread_detach(hilo);
    }

cleanup:
    conexiones_destroy();
    log_destroy(logger);
    config_destroy(config);
    return 0;
}