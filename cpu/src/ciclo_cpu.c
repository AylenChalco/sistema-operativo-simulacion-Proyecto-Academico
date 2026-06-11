#include "ciclo_cpu.h"

#define MOTIVO_FIN_QUANTUM 1
#define MAX_PID_CACHE 1024

static bool contexto_guardado[MAX_PID_CACHE] = { false };
static t_registros_cpu registros_guardados[MAX_PID_CACHE];

void ejecutar_ciclo_cpu() {

    log_info(logger, "## Inicio ciclo de ejecucion");

    while (1) {

        //Variables necesarias
        
        t_msg_tipo tipo_mensaje;

        ssize_t bytes_recibidos = recv(conexion_k_scheduler, &tipo_mensaje, sizeof(tipo_mensaje), MSG_WAITALL);

        if (bytes_recibidos == 0) {
            log_warning(logger, "Kernel Scheduler desconectado");
            break;
        }
        
        switch(tipo_mensaje) {

            case MSG_SYSCALL_KERNEL:

                t_contexto_ejecucion contexto;
                uint32_t pid_recibido;

                //Recibe PID de Scheduler
                recv(conexion_k_scheduler, &(pid_recibido), sizeof(uint32_t), MSG_WAITALL);

                //Avisa a Scheduler que recibio PID correctamente
                //t_msg_tipo mensaje_enviar = MSG_OK;
                //send(conexion_k_scheduler,&mensaje_enviar,sizeof(mensaje_enviar),0);

                //##Recibir el resto del contexto de ejecucion //falta, para el check-3
/*
                //recv(conexion_k_scheduler, &(contexto.registros), sizeof(t_registros_cpu), MSG_WAITALL);

                int cantidad_segmentos;

                //recv(conexion_k_scheduler, &cantidad_segmentos, sizeof(int), MSG_WAITALL);

                contexto.tabla_segmentos = list_create();

                for(int i = 0; i < cantidad_segmentos; i++) {

                    t_segmento* segmento = malloc(sizeof(t_segmento));
                    if(segmento == NULL) {
                        log_error(logger, "Error reservando memoria");
                        break;
                    }
                    ssize_t bytes = recv(conexion_k_scheduler, segmento, sizeof(t_segmento), MSG_WAITALL);

                    if(bytes <= 0) {
                        free(segmento);
                        log_error(logger,"Error recibiendo segmento");
                        break;
                    }

                    list_add(contexto.tabla_segmentos, segmento);
                }*/

                
                 //Mientras no ese implementado MSG_SOLICITUD_CONTEXTO, usar esto
                contexto = hardcodear_contexto_de_prueba(pid_recibido);

                if (pid_recibido < MAX_PID_CACHE && contexto_guardado[pid_recibido]) {
                    contexto.registros = registros_guardados[pid_recibido];
                }
                //---------------------------------------------------------------//

                ejecutar_proceso(&contexto);
                if (contexto.pid < MAX_PID_CACHE) {
                    registros_guardados[contexto.pid] = contexto.registros;
                    contexto_guardado[contexto.pid] = true;
                }

                log_info(logger, "## PID: %d - Finalizó ejecución en CPU", contexto.pid);

                list_destroy_and_destroy_elements(contexto.tabla_segmentos, free);

                break;

            default:

                log_warning(logger,
                            "Mensaje de Scheduler desconocido. No llego ningun PID del proximo proceso");

                break;
        }
        
    }
}


void ejecutar_proceso(t_contexto_ejecucion* contexto) {

    bool ejecutando = true; //false en decode

    while(ejecutando) {

        log_info(logger, "## PID: %d - FETCH - Program Counter: %d",contexto->pid, contexto->registros.REG_PC);
        
        //FETCH
        char* instruccion = fetch(contexto);

        if(instruccion == NULL) {
            log_error(logger, "Error en FETCH");
            /*ejecutando = false;
            continue;*/
            break;
        }

        log_info(logger, "Instruccion recibida: %s", instruccion);

        //DECODE
        t_instruccion instruccion_decodeada = decode(instruccion);

        //EXECUTE
        log_info(logger,
            "## PID: %d - Ejecutando: %s %s %s - %d %d",
            contexto->pid, 
            opcode_to_string(instruccion_decodeada.opcode), 
            registro_to_string(instruccion_decodeada.reg1),
            registro_to_string(instruccion_decodeada.reg2),
            instruccion_decodeada.valor1,
            instruccion_decodeada.valor2);

        bool incrementar_pc = execute(&instruccion_decodeada,contexto);

        // check_interrupt() 

        log_info(logger, "Resultado de incremento: %d - Resultado de syscall: %d", 
        incrementar_pc, 
        es_syscall(instruccion_decodeada.opcode));


         if(incrementar_pc || es_syscall(instruccion_decodeada.opcode)) {
            contexto->registros.REG_PC++;
        }

        if (es_syscall(instruccion_decodeada.opcode)) {
            ejecutando = false;
        } else if (check_interrupt(contexto)) {
            log_warning(logger, "Cerrando ejecucion de proceso");
            ejecutando = false;
        }
        
        free(instruccion);
    }
}

bool check_interrupt(t_contexto_ejecucion* contexto) {
    t_msg_tipo tipo;

    ssize_t bytes = recv(
        conexion_k_scheduler,
        &tipo,
        sizeof(t_msg_tipo),
        MSG_DONTWAIT
    );

    if (bytes < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return false;
        }

        log_error(logger, "Error revisando interrupciones");
        return false;
    }

    if (bytes == 0) {
        log_warning(logger, "Kernel Scheduler desconectado");
        return false;
    }
    log_info(logger, "Tipo recibido en interrupt: %d", tipo);

    if (tipo == MSG_INTERRUPCION) {
        log_warning(logger, "## Interrupción recibida");
        enviar_contexto_a_memory(contexto);
        avisar_interrupcion_a_scheduler(contexto->pid, MOTIVO_FIN_QUANTUM);
        return true;
        
    }

    else{
        log_warning(logger, "Mensaje inesperado durante check_interrupt: %d", tipo);
        return false;
    }

    

   
}

void enviar_contexto_a_memory(t_contexto_ejecucion* contexto) {

    t_paquete* paquete = paquete_create(MSG_ACTUALIZAR_CONTEXTO);

    buffer_add_uint32(paquete->buffer, contexto->pid);
    paquete_enviar(paquete, conexion_k_memory);
    
    /*Adjuntar contexto en el paquete*/
    paquete_destroy(paquete);

    t_msg_tipo respuesta;
    recv(conexion_k_memory, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);

    if (respuesta != MSG_OK) {
        log_error(logger, "Kernel Memory no confirmó actualización de contexto");
    }
    else{
        log_info(logger, "Kernel Memory confirmo actualizacion de contexto");
    }
}

void avisar_interrupcion_a_scheduler(uint32_t pid, uint32_t motivo) {
    t_msg_tipo tipo = MSG_INTERRUPCION;

    send(conexion_k_scheduler, &tipo, sizeof(t_msg_tipo), 0);
    send(conexion_k_scheduler, &pid, sizeof(uint32_t), 0);
    send(conexion_k_scheduler, &motivo, sizeof(uint32_t), 0);
}

bool es_syscall(t_opcode opcode) {
    return opcode == SLEEP ||
           opcode == STDIN ||
           opcode == STDOUT ||
           opcode == MEM_ALLOC ||
           opcode == MEM_FREE ||
           opcode == MUTEX_CREATE ||
           opcode == MUTEX_LOCK ||
           opcode == MUTEX_UNLOCK ||
           opcode == EXIT;
}

//## Inicilizo contexto con valores nulos, para pruebas
t_contexto_ejecucion hardcodear_contexto_de_prueba(uint32_t pid_recibido){
    t_contexto_ejecucion contexto;

    contexto.pid = pid_recibido;

    contexto.registros.REG_PC = 0;
    contexto.registros.REG_AX = 0;
    contexto.registros.REG_BX = 0;
    contexto.registros.REG_CX = 0;
    contexto.registros.REG_DX = 0;

    contexto.registros.REG_EAX = 0;
    contexto.registros.REG_EBX = 0;
    contexto.registros.REG_ECX = 0;
    contexto.registros.REG_EDX = 0;

    contexto.registros.REG_SI = 0;
    contexto.registros.REG_DI = 0;

    contexto.tabla_segmentos = list_create();

    t_segmento* s0 = malloc(sizeof(t_segmento));
    s0->id = 0;
    s0->base = 0;
    s0->limite = 100;
    list_add(contexto.tabla_segmentos, s0);

    t_segmento* s1 = malloc(sizeof(t_segmento));
    s1->id = 1;
    s1->base = 100;
    s1->limite = 100;
    list_add(contexto.tabla_segmentos, s1);

    t_segmento* s2 = malloc(sizeof(t_segmento));
    s2->id = 2;
    s2->base = 200;
    s2->limite = 50;
    list_add(contexto.tabla_segmentos, s2);
    
    return contexto;

}

char* opcode_to_string(t_opcode opcode) {

    switch(opcode) {

        case NOOP:          return "NOOP";
        case SET:           return "SET";
        case SUM:           return "SUM";
        case SUB:           return "SUB";
        case JNZ:           return "JNZ";

        case MOV_IN:        return "MOV_IN";
        case MOV_OUT:       return "MOV_OUT";
        case COPY_MEM:      return "COPY_MEM";

        case SLEEP:         return "SLEEP";

        case STDIN:         return "STDIN";
        case STDOUT:        return "STDOUT";

        case MEM_ALLOC:     return "MEM_ALLOC";
        case MEM_FREE:      return "MEM_FREE";

        case MUTEX_CREATE:  return "MUTEX_CREATE";
        case MUTEX_LOCK:    return "MUTEX_LOCK";
        case MUTEX_UNLOCK:  return "MUTEX_UNLOCK";

        case INIT_PROC:     return "INIT_PROC";

        case EXIT:          return "EXIT";

        default:            return "DESCONOCIDO";
    }
}


// funciones auxiliares
char* registro_to_string(t_registro_handler reg) {

    switch(reg) {

        case AX:    return "AX";
        case BX:    return "BX";
        case CX:    return "CX";
        case DX:    return "DX";

        case EAX:   return "EAX";
        case EBX:   return "EBX";
        case ECX:   return "ECX";
        case EDX:   return "EDX";

        case SI:    return "SI";
        case DI:    return "DI";

        case PC:    return "PC";

        default:    return "NULL";
    }
}

