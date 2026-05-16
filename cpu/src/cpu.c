#include "cpu.h"
#include "conexiones_cpu.h"
#include "inicializar_cpu.h"
#include "comunicaciones_cpu.h"
#include "decode_cpu.h"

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

    /* ---------------- MEMORY STICK ---------------- */

    conexion_m_stick = conectar_y_handshake_stick(ip_stick,puerto_stick);

    if (conexion_m_stick < 0) {
        terminar_programa();
    }

    enviar_id(id_cpu, conexion_m_stick, "MEMORY STICK"); 

    sleep(1);
    
    /* ---------------- PREPARAR CONTEXTO DE EJECUCION (Falta)---------------- */
    
    /*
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
        log_warning(logger, "El Kernel Memory rechazo la escritura/lectura: %d", respuesta);
    } else {
        log_info(logger, "Kernel Memory respondió OK a la la escritura/lectura");
    }

    */

    /* ---------------- INICIAR CICLO INSTRUCCION ---------------- */


    /* ---------------- FETCH ---------------- */

    /* ---------------- DECODE ---------------- */
    
    //Mientras falta Fetch: Inicializo variables para testear. 
    //t_contexto_ejecucion contexto_ejecucion;

    char* linea = strdup("SET AX 1");
    t_instruccion instru_aux;

    instru_aux = decode(linea);
    
    log_info(logger, "Aclaracion: Hay op_code y registros que se pueden ver como numeros, si son del 1 al 20 es normal" );
    log_info(logger,
    "\n"
    "----- INSTRUCCION DECODEADA -----\n"
    "Opcode : %s\n"
    "Reg1   : %s\n"
    "Reg2   : %s\n"
    "Valor1 : %u\n"
    "Valor2 : %u\n"
    "--------------------------------",
    opcode_to_string(instru_aux.opcode),
    registro_to_string(instru_aux.reg1),
    registro_to_string(instru_aux.reg2),
    instru_aux.valor1,
    instru_aux.valor2
);
    free(linea); //Libero memoria

    /* ---------------- EXECUTE ---------------- */


    while (1) {

        t_msg_tipo tipo_mensaje;

        ssize_t bytes_recibidos = recv(conexion_k_scheduler, &tipo_mensaje, sizeof(tipo_mensaje), MSG_WAITALL);

        if (bytes_recibidos == 0) {
            log_warning(logger, "Kernel Scheduler desconectado");
            break;
        }

        //ejecutar_mas_procesos
    }

    terminar_programa();

    
    return 0;

}


void terminar_programa() {
    cerrar_conexiones();
    liberar_memoria();
    exit(EXIT_FAILURE);
}

//funciones auxiliares por mientras: 
char* opcode_to_string(t_opcode opcode) {

    switch(opcode) {

        case NOOP: return "NOOP";
        case SET: return "SET";
        case SUM: return "SUM";
        case SUB: return "SUB";

        default: return "DESCONOCIDO";
    }
}

//funciones auxiliares por mientras: 
char* registro_to_string(t_registro_handler reg) {

    switch(reg) {

        case AX: return "AX";
        case BX: return "BX";
        case CX: return "CX";

        default: return "NULL";
    }
}

