#include "cpu.h"

 t_log* logger;
 t_config* config;
 uint32_t * pid;

int conexion_k_scheduler;
int conexion_k_memory;
int conexion_m_stick;
t_list* lista_sticks;

uint32_t tamanio_maximo_segmento = 0;

int main(int argc, char* argv[]) {

    char* config_path = argv[1];
    char* id_string = argv[2];

	char* ip_kernel_scheduler;
	char* puerto_kernel_scheduler;
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* log_level;
    char* ip_stick;
    char* puerto_stick;

    conexion_k_scheduler =-1;
    conexion_k_memory    =-1;
    conexion_m_stick     =-1;


    /* ---------------- VALIDAR PARAMETROS DE ENTRADA ---------------- */

    if(argc < 3){
      fprintf(stderr, "Uso: %s [Archivo Config] [Identificador]\n", argv[0]);
      exit(EXIT_FAILURE);
}

    int id_cpu = validar_id_cpu(id_string);

    /* ---------------- ARCHIVOS DE CONFIGURACION ---------------- */

    abrir_config(config_path);

     /* ---------------- CARGAR VALORES DEL CONFIG ---------------- */

    printf("Cargado valores...\n");

    ip_kernel_scheduler = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    puerto_kernel_scheduler = config_get_string_value(config, "PUERTO_KERNEL_SCHEDULER");
    ip_kernel_memory = config_get_string_value(config, "IP_KERNEL_MEMORY");
    puerto_kernel_memory= config_get_string_value(config, "PUERTO_KERNEL_MEMORY");
    ip_stick = config_get_string_value(config, "IP_STICK");
    puerto_stick= config_get_string_value(config, "PUERTO_STICK");

    log_level = config_get_string_value(config, "LOG_LEVEL");
    

    printf("Carga de valores exitosa\n");
    /* ---------------- LOGGING ---------------- */
    
    iniciar_logger_CPU(id_string, log_level) ;


    /* ---------------- CONEXIONES ---------------- */

    /* ---------------- KERNEL SCHEDULER ---------------- */

    conexion_k_scheduler = conectar_y_handshake_scheduler(ip_kernel_scheduler,puerto_kernel_scheduler);

    if (conexion_k_scheduler < 0) {
        terminar_programa();
    }

    enviar_id(id_cpu, conexion_k_scheduler, "KERNEL SCHEDULER");

    /* ---------------- KERNEL MEMORY ---------------- */

    conexion_k_memory = conectar_y_handshake_memory(ip_kernel_memory,puerto_kernel_memory);

    if (conexion_k_memory < 0) {
        terminar_programa();
    }

    enviar_id(id_cpu, conexion_k_memory, "KERNEL MEMORY"); 
    if (!solicitar_tamanio_maximo_segmento(conexion_k_memory, &tamanio_maximo_segmento)) terminar_programa();

    /* ---------------- MEMORY STICK ---------------- */
    
    lista_sticks = solicitar_lista_sticks(conexion_k_memory);
    if (lista_sticks == NULL) {
        terminar_programa();
    }

    bool conexion_sticks_ok = conectar_todas_las_sticks(lista_sticks, ip_stick, id_cpu);
        if (!conexion_sticks_ok) {
            terminar_programa();
        }

    

    /* ---------------- INICIAR CICLO INSTRUCCION ---------------- */

    /* ---------------- ESPERA ---------------- */
    // Para testing continuo:
    ejecutar_ciclo_cpu(ip_stick, (uint32_t) id_cpu);
    // Para salir Ctrl+C
    
    /* ---------------- LIBERAR MEMORIA ---------------- */

    log_info(logger, "## El programa funciono correctamente, ha llegado a su FIN");

    terminar_programa();

    
    return 0;

}


void terminar_programa() {
    cerrar_conexiones();
    liberar_memoria();
    exit(EXIT_FAILURE);
}

