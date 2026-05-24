#include "ciclo_cpu.h"
#include "decode_cpu.h"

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

char* fetch(t_contexto_ejecucion* contexto) {

    t_msg_tipo tipo = MSG_FETCH_INSTRUCCION;

    log_info(logger, "Solicito la siguiente instruccion..");

    //pide instruccion a K memory del pid .... en el pc ...
    t_paquete* paquete = paquete_create(MSG_FETCH_INSTRUCCION);

    buffer_add_uint32(paquete->buffer, contexto->pid);
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_PC);

    paquete_enviar(paquete, conexion_k_memory);

    paquete_destroy(paquete);

    log_info(logger, "Espero la siguiente instruccion..");

    int tamanio_instruccion;

    //recibe instruccion de K memory
    ssize_t bytes_recibidos = recv(conexion_k_memory, &tamanio_instruccion, sizeof(int), MSG_WAITALL);//recibe el tamanioo de instruccion de K memory

    if(bytes_recibidos <= 0) {
        log_error(logger, "Error recibiendo tamaño de instrucción");
        return NULL;
    }

    log_info(logger, "Tamaño:  %d", tamanio_instruccion);

    if(tamanio_instruccion==0){
      log_error(logger, "## No se encontro instruccion %d en Memory", contexto->registros.REG_PC);
       return NULL;
    }

    char* instruccion = malloc(tamanio_instruccion + 1);

    if(instruccion == NULL) {
        log_error(logger, "Error reservando memoria");
        return NULL;
    }

    bytes_recibidos = recv(conexion_k_memory, instruccion, tamanio_instruccion, MSG_WAITALL);

    if(bytes_recibidos <= 0) {
        log_error(logger, "Error recibiendo instrucción");
        free(instruccion);
        return NULL;
    }

    instruccion[tamanio_instruccion] = '\0';

    log_info(logger,"## PID: %d - FETCH - PC: %d",contexto->pid,contexto->registros.REG_PC);

    return instruccion;
}

bool execute(t_instruccion* instruccion,t_contexto_ejecucion* contexto) {

    switch(instruccion->opcode) {
        case NOOP:
            log_info(logger, "Ejecutando NOOP"); //no hace nada
            return true;

        case SET:
            ejecutar_set(instruccion,contexto);
            return true;

        case SUM:
            ejecutar_sum(instruccion,contexto);
            return true;

        case SUB:
            ejecutar_sub(instruccion,contexto);
            return true;

        case JNZ:
            return ejecutar_jnz(instruccion,contexto);

        case MOV_IN:    //al implementar MMU van a cambiar movin movout y copymem, 
            ejecutar_mov_in(instruccion, contexto);
            return true;

        case MOV_OUT:
            ejecutar_mov_out(instruccion, contexto);
            return true;

        case COPY_MEM:
            ejecutar_copy_mem(instruccion, contexto);
            return true;

        case SLEEP:
        case STDIN:
        case STDOUT:
        case MEM_ALLOC:
        case MEM_FREE:
        case MUTEX_CREATE:
        case MUTEX_LOCK:
        case MUTEX_UNLOCK:
        case INIT_PROC:
        case EXIT:
            return ejecutar_syscall(instruccion, contexto);

        default:
            log_warning(logger,"Instruccion desconocida");
            return true;
    }
}

// Obtiene un registro de la CPU segun el enum recibido y devuelve
// un puntero al registro real junto con el tamaño del mismo (8 o 32 bits).
t_registro obtener_registro(t_contexto_ejecucion* contexto, t_registro_handler reg) {

    t_registro reg_aux;

    switch(reg) {
        case AX:
            reg_aux.registro = &(contexto->registros.REG_AX);
            reg_aux.tamanio = sizeof(uint8_t);
            break;

        case BX:
            reg_aux.registro = &(contexto->registros.REG_BX);
            reg_aux.tamanio = sizeof(uint8_t);
            break;

        case CX:
            reg_aux.registro = &(contexto->registros.REG_CX);
            reg_aux.tamanio = sizeof(uint8_t);
            break;

        case DX:
            reg_aux.registro = &(contexto->registros.REG_DX);
            reg_aux.tamanio = sizeof(uint8_t);
            break;

        case EAX:
            reg_aux.registro = &(contexto->registros.REG_EAX);
            reg_aux.tamanio = sizeof(uint32_t);
            break;

        case EBX:
            reg_aux.registro = &(contexto->registros.REG_EBX);
            reg_aux.tamanio = sizeof(uint32_t);
            break;

        case ECX:
            reg_aux.registro = &(contexto->registros.REG_ECX);
            reg_aux.tamanio = sizeof(uint32_t);
            break;

        case EDX:
            reg_aux.registro = &(contexto->registros.REG_EDX);
            reg_aux.tamanio = sizeof(uint32_t);
            break;

        case SI:
            reg_aux.registro = &(contexto->registros.REG_SI);
            reg_aux.tamanio = sizeof(uint32_t);
            break;

        case DI:
            reg_aux.registro = &(contexto->registros.REG_DI);
            reg_aux.tamanio = sizeof(uint32_t);
            break;

        case PC:
            reg_aux.registro = &(contexto->registros.REG_PC);
            reg_aux.tamanio = sizeof(uint32_t);
            break;

        default:
            reg_aux.registro = NULL;
            reg_aux.tamanio = 0;
            break;
    }

    return reg_aux;
}
// Lee el valor de un registro de la CPU, manejando automaticamente si el registro es uint8_t o uint32_t.
uint32_t leer_registro(t_contexto_ejecucion* contexto, t_registro_handler reg) {

    t_registro registro = obtener_registro(contexto, reg);

    if(registro.registro == NULL) {
        return 0;
    }

    if(registro.tamanio == sizeof(uint8_t)) {
        return *((uint8_t*) registro.registro);
    }

    return *((uint32_t*) registro.registro);
}
// Escribe un valor en un registro de la CPU, manejando automaticamente si el registro es uint8_t o uint32_t.
void escribir_registro(t_contexto_ejecucion* contexto, t_registro_handler reg, uint32_t valor) {

    t_registro registro = obtener_registro(contexto, reg);

    if(registro.registro == NULL) {
        return;
    }

    if(registro.tamanio == sizeof(uint8_t)) {
        *((uint8_t*) registro.registro) = (uint8_t) valor;
    }
    else {
        *((uint32_t*) registro.registro) = valor;
    }
}

void ejecutar_set(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {
    escribir_registro(contexto,instruccion->reg1,instruccion->valor1);
    log_info(logger,"SET realizado");
}

void ejecutar_sum(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t valor_destino = leer_registro(contexto,instruccion->reg1);
    uint32_t valor_origen = leer_registro(contexto,instruccion->reg2);

    escribir_registro(contexto,instruccion->reg1,valor_destino + valor_origen);

    log_info(logger,"SUM realizado");
}

void ejecutar_sub(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t valor_destino = leer_registro(contexto,instruccion->reg1);
    uint32_t valor_origen = leer_registro(contexto,instruccion->reg2);

    escribir_registro(contexto,instruccion->reg1,valor_destino - valor_origen);

    log_info(logger,"SUB realizado");
}

bool ejecutar_jnz(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t valor_registro = leer_registro(contexto,instruccion->reg1);

    if(valor_registro != 0) {
        contexto->registros.REG_PC = instruccion->valor1;
        log_info(logger,"JNZ realizado");
        return false;
    }

    return true;
}

void ejecutar_mov_in(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t direccion_logica = leer_registro(contexto, SI);

    // Enviar lectura/escritura de memoria (IMPORTANTE QUE SEA CON PAQUETES!!)
    t_paquete* paquete = paquete_create(MSG_MOV_IN); //Despues entraran mas datos al paquete
    paquete_enviar(paquete, conexion_k_memory);
    paquete_destroy(paquete);
    /*
    // envía la dirección lógica desde donde leer
    send(conexion_k_memory, &direccion_logica, sizeof(uint32_t), 0);

    uint32_t valor;
    // recibe el valor leído desde memoria
    recv(conexion_k_memory, &valor, sizeof(uint32_t), MSG_WAITALL);
    escribir_registro(contexto, instruccion->reg1, valor);*/
    
    //## Para Check-2 , con que reciba un MSG_OK como respuesta alcanza
    t_msg_tipo tipo;
    recv(conexion_k_memory,&tipo,sizeof(t_msg_tipo),MSG_WAITALL);
    if(tipo != MSG_OK) {
        log_error(logger,"Kernel Memory no respondió OK en MOV_IN");}
    else{
        log_info(logger, "MOV_IN realizado");
    }
}

void ejecutar_mov_out(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t direccion_logica = leer_registro(contexto, DI);
    uint32_t valor = leer_registro(contexto, instruccion->reg1);
    
    // Enviar lectura/escritura de memoria (IMPORTANTE QUE SEA CON PAQUETES!!)
    t_paquete* paquete = paquete_create(MSG_MOV_OUT); //Despues entraran mas datos al paquete
    paquete_enviar(paquete, conexion_k_memory);
    paquete_destroy(paquete);
    // envía la dirección lógica donde escribir
    //send(conexion_k_memory, &direccion_logica, sizeof(uint32_t), 0);
    // envía el valor que debe guardarse en memoria
    //send(conexion_k_memory, &valor, sizeof(uint32_t), 0);

    //## Para Check-2 , con que reciba un MSG_OK como respuesta alcanza
    t_msg_tipo tipo;
    recv(conexion_k_memory,&tipo,sizeof(t_msg_tipo),MSG_WAITALL);
    if(tipo != MSG_OK) {
        log_error(logger,"Kernel Memory no respondió OK en MOV_IN");}
    else{
        log_info(logger, "MOV_OUT realizado");
    }

   
}

void ejecutar_copy_mem(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t direccion_origen = leer_registro(contexto, SI);
    uint32_t direccion_destino = leer_registro(contexto, DI);
    uint32_t tamanio = leer_registro(contexto, instruccion->reg1);

    // Enviar lectura/escritura de memoria (IMPORTANTE QUE SEA CON PAQUETES!!)
    t_paquete* paquete = paquete_create(MSG_COPY_MEM); //Despues entraran mas datos al paquete
    paquete_enviar(paquete, conexion_k_memory);
    paquete_destroy(paquete); 
    /*
    // envía la dirección lógica origen
    send(conexion_k_memory, &direccion_origen, sizeof(uint32_t), 0);
    // envía la dirección lógica destino
    send(conexion_k_memory, &direccion_destino, sizeof(uint32_t), 0);
    // envía la cantidad de bytes a copiar
    send(conexion_k_memory, &tamanio, sizeof(uint32_t), 0); */

    //## Para Check-2 , con que reciba un MSG_OK como respuesta alcanza
    t_msg_tipo tipo;
    recv(conexion_k_memory,&tipo,sizeof(t_msg_tipo),MSG_WAITALL);
    if(tipo != MSG_OK) {
        log_error(logger,"Kernel Memory no respondió OK en COPY_MEM");}
    else{
        log_info(logger, "COPY_MEM realizado");
    }

}


bool ejecutar_syscall(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    t_msg_tipo tipo;

    switch(instruccion->opcode) {

        case SLEEP: {
            t_paquete* paquete = paquete_create(MSG_IO_SLEEP);

            buffer_add_uint32(paquete->buffer, contexto->pid);
            buffer_add_uint32(paquete->buffer, instruccion->valor1);

            paquete_enviar(paquete, conexion_k_scheduler);
            paquete_destroy(paquete);

            log_info(logger,
                     "Syscall SLEEP enviada al Kernel Scheduler - PID: %u - Tiempo: %u ms",
                     contexto->pid,
                     instruccion->valor1);

            return false;
        }

        case STDIN: {
            uint32_t dir_logica = leer_registro(contexto, instruccion->reg1);
            uint32_t tamanio = leer_registro(contexto, instruccion->reg2);

            t_paquete* paquete = paquete_create(MSG_IO_STDIN);

            buffer_add_uint32(paquete->buffer, contexto->pid);
            buffer_add_uint32(paquete->buffer, dir_logica);
            buffer_add_uint32(paquete->buffer, tamanio);

            paquete_enviar(paquete, conexion_k_scheduler);
            paquete_destroy(paquete);

            log_info(logger,
                    "Syscall STDIN enviada al Kernel Scheduler - PID: %u - Dir: %u - Tamaño: %u",
                    contexto->pid,
                    dir_logica,
                    tamanio);

            return false;
        }

        case STDOUT: {
            uint32_t dir_logica = leer_registro(contexto, instruccion->reg1);
            uint32_t tamanio = leer_registro(contexto, instruccion->reg2);

            t_paquete* paquete = paquete_create(MSG_IO_STDOUT);

            buffer_add_uint32(paquete->buffer, contexto->pid);
            buffer_add_uint32(paquete->buffer, dir_logica);
            buffer_add_uint32(paquete->buffer, tamanio);

            paquete_enviar(paquete, conexion_k_scheduler);
            paquete_destroy(paquete);

            log_info(logger,
                    "Syscall STDOUT enviada al Kernel Scheduler - PID: %u - Dir: %u - Tamaño: %u",
                    contexto->pid,
                    dir_logica,
                    tamanio);

            return false;
        }

        case MEM_ALLOC: {
            tipo = MSG_MEM_ALLOC;
            break;
        }
        case MEM_FREE: {
            tipo = MSG_MEM_FREE;
            break;
        }
        case MUTEX_CREATE:
        case MUTEX_LOCK:
        case MUTEX_UNLOCK:
        case INIT_PROC:
        case EXIT: {
            t_msg_tipo tipo = MSG_EXIT;

            send(conexion_k_scheduler, &tipo, sizeof(tipo), 0);
            send(conexion_k_scheduler, &(contexto->pid), sizeof(uint32_t), 0);

            log_info(logger, "Syscall EXIT enviada al Kernel Scheduler - PID: %u", contexto->pid);

            return false;
        }

        default:
            log_error(logger, "Syscall desconocida");
            return true;
    }

    //se pausa la cpu
    send(conexion_k_scheduler, &tipo, sizeof(tipo), 0);

    if(tipo == MSG_SYSCALL_KERNEL) {
        send(conexion_k_scheduler,&(instruccion->opcode),sizeof(t_opcode),0);
    }

    // enviar contexto actualizado -- aun no enviamos tabla de segmentos
    send(conexion_k_scheduler,&(contexto->pid),sizeof(uint32_t),0);
    //send(conexion_k_scheduler,&(contexto->registros),sizeof(t_registros_cpu),0);

    log_info(logger, "Syscall enviada al Kernel Scheduler");

    return false; 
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
           opcode == INIT_PROC ||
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

