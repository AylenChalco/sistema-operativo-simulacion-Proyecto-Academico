#include "cpu.h"
#include "conexiones_cpu.h"
#include "inicializar_cpu.h"
#include "envio_id_cpu.h"
#include "ciclo_cpu.h"

 t_log* logger;
 t_config* config;
 uint32_t * pid;

int conexion_k_scheduler;
int conexion_k_memory;
int conexion_m_stick;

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

    int id_cpu = parsear_id_cpu(id_string);

    if (id_cpu == -1) {
        fprintf(stderr, "ID inválido\n");
        exit(EXIT_FAILURE);
    }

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

    /* ---------------- MEMORY STICK ---------------- */

    conexion_m_stick = conectar_y_handshake_stick(ip_stick,puerto_stick);

    if (conexion_m_stick < 0) {
        terminar_programa();
    }

    enviar_id(id_cpu, conexion_m_stick, "MEMORY STICK"); 

    sleep(1);
    
    /* ---------------- ---------------- */
    
    ssize_t bytes;
    
    
    //Recibo PID del Scheduler
    bytes = recv(conexion_k_scheduler, &pid, sizeof(pid), 0);
    if(bytes < 0){
        log_error(logger, "No se recibio PID del SCHEDULER");
    }
    else{
        log_info(logger, "PID : %ls recibido exitosamente", pid);
    }

    //ENVIO CONTEXTO_EJECUCION a MEMORY (Mientras solo envio un mensaje)
    t_msg_tipo tipo = MSG_OK;
    send(conexion_k_memory, &tipo, sizeof(t_msg_tipo), 0);

    //Recibo confirmacion o rechazo
    t_msg_tipo respuesta;
    bytes = recv(conexion_k_memory, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);

    if (bytes <= 0) {
        log_error(logger, "Error o desconexion al recibir respuesta de Kernel Memory");
        terminar_programa();
    }

    if (respuesta != MSG_OK) {
        log_warning(logger, "El Kernel Memory rechazo la escritura/lectura: %s", respuesta);
    } else {
        log_info(logger, "Kernel Memory respondió OK a la la escritura/lectura");
    }

    

    /* ---------------- ESPERA ---------------- */
    // Para testing continuo:
    ejecutar_ciclo_cpu();
    // Para salir Ctrl+C
    

    /* ---------------- LIBERAR MEMORIA ---------------- */

    log_info(logger, "El programa funciono correctamente, ha llegado a su FIN");

    terminar_programa();

    
    return 0;

}

/*-------------------FUNCIONES AUXILIARES---------------------*/

int parsear_id_cpu(char* str) {
    char* endptr;
    long val = strtol(str, &endptr, 10);

    if (*endptr != '\0') {
        return -1; // no es número puro
    }

    if (val < 0 || val > INT_MAX) {
        return -1; // fuera de rango
    }

    return (int) val;
}


/* ---------------- TERMINAR PROGRAMA ---------------- */
//Delega funciones
void terminar_programa() {
    cerrar_conexiones();
    liberar_memoria();
    exit(EXIT_FAILURE);
}

//Libera memoria de log y config
void liberar_memoria(){

    log_info(logger, "Liberando Memoria...");

    if(logger!= NULL){
        log_destroy(logger);
    }

    if(config!= NULL){
        config_destroy(config);
    }
    
    
}

//Cierra conexiones
void cerrar_conexiones(){
    if (conexion_k_scheduler != -1) {
        close(conexion_k_scheduler);
        log_info(logger, "Conexion Kernel Scheduler cerrada");
    }

    if (conexion_k_memory != -1) {
        close(conexion_k_memory);
        log_info(logger, "Conexion Kernel Memory cerrada");
    }

    if (conexion_m_stick != -1) {
        close(conexion_m_stick);
        log_info(logger, "Conexion Memory Stick cerrada");
    }

} 
