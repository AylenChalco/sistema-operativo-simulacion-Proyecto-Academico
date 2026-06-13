#include "execute_cpu.h"

bool execute(t_instruccion* instruccion,t_contexto_ejecucion* contexto) {

    switch(instruccion->opcode) {
        case NOOP:
            log_info(logger, "Ejecutando NOOP"); //no hace nada
            return true;

        case SET:
            ejecutar_set(instruccion,contexto);
            return instruccion->reg1 != PC;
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
        case INIT_PROC:
            ejecutar_init_proc(instruccion, contexto);
            return true;

        case SLEEP:
        case STDIN:
        case STDOUT:
        case MEM_ALLOC:
        case MEM_FREE:
        case MUTEX_CREATE:
        case MUTEX_LOCK:
        case MUTEX_UNLOCK:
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
/*
void ejecutar_mov_in(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    // Enviar lectura/escritura de memoria (IMPORTANTE QUE SEA CON PAQUETES!!)
    t_paquete* paquete = paquete_create(MSG_MOV_IN); //Despues entraran mas datos al paquete
    paquete_enviar(paquete, conexion_k_memory);
    paquete_destroy(paquete);
    
    //## Para Check-2 , con que reciba un MSG_OK como respuesta alcanza
    t_msg_tipo tipo;
    recv(conexion_k_memory,&tipo,sizeof(t_msg_tipo),MSG_WAITALL);
    if(tipo != MSG_OK) {
        log_error(logger,"Kernel Memory no respondió OK en MOV_IN");}
    else{
        log_info(logger, "MOV_IN realizado");
    }
}*/

void ejecutar_mov_in(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t dir_logica = leer_registro(contexto, SI);

    t_registro registro_destino = obtener_registro(contexto, instruccion->reg1);

    t_direccion_fisica dir = traducir_direccion(contexto,dir_logica,registro_destino.tamanio,TAM_MAX_SEGMENTO);

    if(dir.segmentation_fault) {
        enviar_seg_fault(contexto);
        return;
    }

    t_paquete* paquete = paquete_create(MSG_MOV_IN);

    buffer_add_uint32(paquete->buffer, contexto->pid);
    buffer_add_uint32(paquete->buffer, dir.direccion_fisica);
    buffer_add_uint32(paquete->buffer, registro_destino.tamanio);

    paquete_enviar(paquete, conexion_k_memory);

    paquete_destroy(paquete);

    t_paquete* respuesta = paquete_recibir(conexion_k_memory);

    uint32_t valor = buffer_read_uint32(respuesta->buffer);

    escribir_registro(contexto, instruccion->reg1, valor);

    paquete_destroy(respuesta);

    log_info(logger,"PID: %u - Acción: LEER - Dirección Física: %u - Valor: %u",contexto->pid,dir.direccion_fisica,valor);
}

/*
void ejecutar_mov_out(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {
  
    // Enviar lectura/escritura de memoria (IMPORTANTE QUE SEA CON PAQUETES!!)
    t_paquete* paquete = paquete_create(MSG_MOV_OUT); //Despues entraran mas datos al paquete
    paquete_enviar(paquete, conexion_k_memory);
    paquete_destroy(paquete);

    //## Para Check-2 , con que reciba un MSG_OK como respuesta alcanza
    t_msg_tipo tipo;
    recv(conexion_k_memory,&tipo,sizeof(t_msg_tipo),MSG_WAITALL);
    if(tipo != MSG_OK) {
        log_error(logger,"Kernel Memory no respondió OK en MOV_IN");}
    else{
        log_info(logger, "MOV_OUT realizado");
    }
}*/

void ejecutar_mov_out(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t dir_logica = leer_registro(contexto, DI);

    t_registro registro = obtener_registro(contexto, instruccion->reg1);

    t_direccion_fisica dir = traducir_direccion(contexto,dir_logica,registro.tamanio,TAM_MAX_SEGMENTO);

    if(dir.segmentation_fault) {
        enviar_seg_fault(contexto);
        return;
    }

    uint32_t valor = leer_registro(contexto, instruccion->reg1);

    t_paquete* paquete = paquete_create(MSG_MOV_OUT);

    buffer_add_uint32(paquete->buffer, contexto->pid);
    buffer_add_uint32(paquete->buffer, dir.direccion_fisica);
    buffer_add_uint32(paquete->buffer, registro.tamanio);
    buffer_add_uint32(paquete->buffer, valor);

    paquete_enviar(paquete, conexion_k_memory);

    paquete_destroy(paquete);

    t_paquete* respuesta = paquete_recibir(conexion_k_memory);

    if(respuesta->codigo_operacion != MSG_OK) {
        log_error(logger, "Error en MOV_OUT");
    }

    paquete_destroy(respuesta);

    log_info(logger,"PID: %u - Acción: ESCRIBIR - Dirección Física: %u - Valor: %u",contexto->pid,dir.direccion_fisica,valor);
}

/*
void ejecutar_copy_mem(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    // Enviar lectura/escritura de memoria (IMPORTANTE QUE SEA CON PAQUETES!!)
    t_paquete* paquete = paquete_create(MSG_COPY_MEM); //Despues entraran mas datos al paquete
    paquete_enviar(paquete, conexion_k_memory);
    paquete_destroy(paquete); 
 
     //## Para Check-2 , con que reciba un MSG_OK como respuesta alcanza
    t_msg_tipo tipo;
    recv(conexion_k_memory,&tipo,sizeof(t_msg_tipo),MSG_WAITALL);
    if(tipo != MSG_OK) {
        log_error(logger,"Kernel Memory no respondió OK en COPY_MEM");}
    else{
        log_info(logger, "COPY_MEM realizado");
    }
}*/

void ejecutar_copy_mem(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t tamanio = leer_registro(contexto, instruccion->reg1);

    uint32_t origen_logico = leer_registro(contexto, SI);

    uint32_t destino_logico = leer_registro(contexto, DI);

    t_direccion_fisica origen = traducir_direccion(contexto,origen_logico,tamanio,TAM_MAX_SEGMENTO);

    t_direccion_fisica destino = traducir_direccion(contexto,destino_logico,tamanio,TAM_MAX_SEGMENTO);

    if(origen.segmentation_fault || destino.segmentation_fault) {
        enviar_seg_fault(contexto);
        return;
    }

    t_paquete* paquete = paquete_create(MSG_COPY_MEM);

    buffer_add_uint32(paquete->buffer, contexto->pid);
    buffer_add_uint32(paquete->buffer, origen.direccion_fisica);
    buffer_add_uint32(paquete->buffer, destino.direccion_fisica);
    buffer_add_uint32(paquete->buffer, tamanio);

    paquete_enviar(paquete, conexion_k_memory);

    paquete_destroy(paquete);

    t_paquete* respuesta = paquete_recibir(conexion_k_memory);

    if(respuesta->codigo_operacion != MSG_OK) {
        log_error(logger, "Error en COPY_MEM");
    }

    paquete_destroy(respuesta);

    log_info(logger,"PID: %u - COPY_MEM - Origen: %u - Destino: %u - Tamaño: %u",
            contexto->pid,origen.direccion_fisica,destino.direccion_fisica,tamanio);
}

bool ejecutar_init_proc(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {
    t_paquete* paquete = paquete_create(MSG_INIT_PROC);
    buffer_add_string(paquete->buffer, instruccion->archivo);
    buffer_add_uint32(paquete->buffer, instruccion->valor1);
    paquete_enviar(paquete, conexion_k_scheduler);
    paquete_destroy(paquete);

    log_info(logger, "Syscall INIT_PROC enviada - PID: %u - Archivo: %s",
             contexto->pid, instruccion->archivo);

    return true;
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
            t_paquete* paquete = paquete_create(MSG_MEM_ALLOC);

            buffer_add_uint32(paquete->buffer, contexto->pid);
            buffer_add_uint32(paquete->buffer, instruccion->valor1); // id segmento
            buffer_add_uint32(paquete->buffer, instruccion->valor2); // tamaño

            paquete_enviar(paquete, conexion_k_scheduler);
            paquete_destroy(paquete);

            log_info(logger,
                    "Syscall MEM_ALLOC enviada al Kernel Scheduler - PID: %u - Segmento: %u - Tamaño: %u",
                    contexto->pid,
                    instruccion->valor1,
                    instruccion->valor2);

            return false;
        }
        case MEM_FREE: {
            t_paquete* paquete = paquete_create(MSG_MEM_FREE);

            buffer_add_uint32(paquete->buffer, contexto->pid);
            buffer_add_uint32(paquete->buffer, instruccion->valor1); // id segmento

            paquete_enviar(paquete, conexion_k_scheduler);
            paquete_destroy(paquete);

            log_info(logger,
                    "Syscall MEM_FREE enviada al Kernel Scheduler - PID: %u - Segmento: %u",
                    contexto->pid,
                    instruccion->valor1);

            return false;
        }
        case MUTEX_CREATE:
        case MUTEX_LOCK:
        case MUTEX_UNLOCK:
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