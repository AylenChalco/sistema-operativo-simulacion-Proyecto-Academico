#include "execute_cpu.h"

bool execute(t_instruccion* instruccion, t_contexto_ejecucion* contexto, bool* hubo_segmentation_fault) {
    *hubo_segmentation_fault = false; //Por defecto, la instrucción no produce un segmentation fault.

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

        case MOV_IN:
            if (!ejecutar_mov_in(instruccion, contexto)) {
                *hubo_segmentation_fault = true;
                return false;
            }
            return true;

        case MOV_OUT:
            if (!ejecutar_mov_out(instruccion, contexto)) {
                *hubo_segmentation_fault = true;
                return false;
            }
            return true;

        case COPY_MEM:
            if (!ejecutar_copy_mem(instruccion, contexto)) {
                *hubo_segmentation_fault = true;
                return false;
            }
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

static bool leer_desde_sticks(uint32_t pid, uint32_t direccion_fisica, uint32_t tamanio, void* destino) {

    if (destino == NULL || tamanio == 0 || tamanio > sizeof(uint32_t)) return false;

    uint32_t bytes_leidos = 0;

    while (bytes_leidos < tamanio) {
        uint32_t direccion_actual = direccion_fisica + bytes_leidos;

        t_stick_info* stick = obtener_stick_por_direccion(direccion_actual);

        if (stick == NULL) {
            log_error(logger, "No existe Memory Stick para la direccion fisica %u", direccion_actual);
            return false;
        }

        uint32_t direccion_local = direccion_actual - stick->base;
        uint32_t espacio_disponible = stick->tamanio - direccion_local;
        uint32_t bytes_pendientes = tamanio - bytes_leidos;

        uint32_t tamanio_fragmento = bytes_pendientes < espacio_disponible ? bytes_pendientes : espacio_disponible;

        t_paquete* paquete = paquete_create(MSG_MOV_IN);

        buffer_add_uint32(paquete->buffer, pid);
        buffer_add_uint32(paquete->buffer, direccion_local);
        buffer_add_uint32(paquete->buffer, tamanio_fragmento);

        paquete_enviar(paquete, stick->fd);
        paquete_destroy(paquete);

        t_paquete* respuesta = paquete_recibir(stick->fd);

        if (respuesta == NULL) {
            log_error(logger, "Memory Stick desconectada durante MOV_IN");
            return false;
        }

        if (respuesta->codigo_operacion != MSG_OK || respuesta->buffer == NULL || respuesta->buffer->size < sizeof(uint32_t)) {
            log_error(logger, "Fragmento de MOV_IN rechazado por Memory Stick");
            paquete_destroy(respuesta);
            return false;
        }

        uint32_t valor_fragmento = buffer_read_uint32(respuesta->buffer);

        memcpy((char*) destino + bytes_leidos, &valor_fragmento, tamanio_fragmento);

        paquete_destroy(respuesta);

        bytes_leidos += tamanio_fragmento;
    }

    return true;
}

static bool escribir_en_sticks(uint32_t pid, uint32_t direccion_fisica, uint32_t tamanio, const void* origen) {

    if (origen == NULL || tamanio == 0 || tamanio > sizeof(uint32_t)) return false;

    uint32_t bytes_escritos = 0;

    while (bytes_escritos < tamanio) {
        uint32_t direccion_actual = direccion_fisica + bytes_escritos;

        t_stick_info* stick = obtener_stick_por_direccion(direccion_actual);

        if (stick == NULL) {
            log_error(logger, "No existe Memory Stick para la direccion fisica %u", direccion_actual);
            return false;
        }

        uint32_t direccion_local = direccion_actual - stick->base;
        uint32_t espacio_disponible = stick->tamanio - direccion_local;
        uint32_t bytes_pendientes = tamanio - bytes_escritos;

        // Se escribe solamente la parte que entra en el Memory Stick actual
        uint32_t tamanio_fragmento = bytes_pendientes < espacio_disponible ? bytes_pendientes : espacio_disponible;

        uint32_t valor_fragmento = 0;

        memcpy(&valor_fragmento, (const char*) origen + bytes_escritos, tamanio_fragmento);

        t_paquete* paquete = paquete_create(MSG_MOV_OUT);

        buffer_add_uint32(paquete->buffer, pid);
        buffer_add_uint32(paquete->buffer, direccion_local);
        buffer_add_uint32(paquete->buffer, tamanio_fragmento);
        buffer_add_uint32(paquete->buffer, valor_fragmento);

        paquete_enviar(paquete, stick->fd);
        paquete_destroy(paquete);

        t_paquete* respuesta = paquete_recibir(stick->fd);

        if (respuesta == NULL) {
            log_error(logger, "Memory Stick desconectada durante MOV_OUT");
            return false;
        }

        if (respuesta->codigo_operacion != MSG_OK) {
            log_error(logger, "Fragmento de MOV_OUT rechazado por Memory Stick");

            paquete_destroy(respuesta);
            return false;
        }

        paquete_destroy(respuesta);

        bytes_escritos += tamanio_fragmento;
    }

    return true;
}


bool ejecutar_mov_in(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {
    uint32_t dir_logica = leer_registro(contexto, SI);

    t_registro registro_destino =obtener_registro(contexto, instruccion->reg1);

    if (registro_destino.registro == NULL) {
        log_error(logger, "Registro destino invalido en MOV_IN");
        return false;
    }

    t_direccion_fisica dir = traducir_direccion(contexto, dir_logica, registro_destino.tamanio, tamanio_maximo_segmento);

   
    if (dir.segmentation_fault) return false; //Primero se comprueba el limite del segmento

    uint32_t valor = 0;

    bool lectura_correcta = leer_desde_sticks(contexto->pid, dir.direccion_fisica, registro_destino.tamanio, &valor);

    if (!lectura_correcta) return false;

    escribir_registro(contexto, instruccion->reg1, valor);

    log_info(logger, "PID: %u - Acción: LEER - Dirección Física: %u - Valor: %u", contexto->pid, dir.direccion_fisica, valor);

    return true;
}


bool ejecutar_mov_out(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {
    uint32_t dir_logica = leer_registro(contexto, DI);

    t_registro registro = obtener_registro(contexto, instruccion->reg1);

    if (registro.registro == NULL) {
        log_error(logger, "Registro origen invalido en MOV_OUT");
        return false;
    }

    t_direccion_fisica dir = traducir_direccion(contexto, dir_logica, registro.tamanio, tamanio_maximo_segmento);

    if (dir.segmentation_fault) return false;

    uint32_t valor = leer_registro(contexto, instruccion->reg1);

    bool escritura_correcta = escribir_en_sticks(contexto->pid, dir.direccion_fisica, registro.tamanio, &valor);

    if (!escritura_correcta) return false;

    log_info(logger, "PID: %u - Acción: ESCRIBIR - Dirección Física: %u - Valor: %u", contexto->pid, dir.direccion_fisica, valor);

    return true;
}


bool ejecutar_copy_mem(t_instruccion* instruccion, t_contexto_ejecucion* contexto) {

    uint32_t tamanio = leer_registro(contexto, instruccion->reg1);
    uint32_t origen_logico = leer_registro(contexto, SI);
    uint32_t destino_logico = leer_registro(contexto, DI);

    t_direccion_fisica origen = traducir_direccion(contexto,origen_logico,tamanio, tamanio_maximo_segmento);

    t_direccion_fisica destino = traducir_direccion(contexto,destino_logico,tamanio, tamanio_maximo_segmento);

    if (origen.segmentation_fault || destino.segmentation_fault) {
        return false; //El origen o el destino se encuentra fuera de los límites del segmento
    }

    t_paquete* paquete = paquete_create(MSG_COPY_MEM);

    buffer_add_uint32(paquete->buffer, contexto->pid);
    buffer_add_uint32(paquete->buffer, origen.direccion_fisica);
    buffer_add_uint32(paquete->buffer, destino.direccion_fisica);
    buffer_add_uint32(paquete->buffer, tamanio);

    paquete_enviar(paquete, conexion_k_memory);

    paquete_destroy(paquete);

    t_paquete* respuesta = paquete_recibir(conexion_k_memory);

    if (respuesta == NULL) {
        log_error(logger, "Kernel Memory se desconecto durante COPY_MEM");
        return false;
    }

    if(respuesta->codigo_operacion != MSG_OK) {
        log_error(logger, "Error en COPY_MEM");
        paquete_destroy(respuesta);
        return false;
    }

    paquete_destroy(respuesta);

    log_info(logger,"PID: %u - COPY_MEM - Origen: %u - Destino: %u - Tamaño: %u",
            contexto->pid,origen.direccion_fisica,destino.direccion_fisica,tamanio);

    return true;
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
        case MUTEX_UNLOCK: {
            if (instruccion->nombre_mutex == NULL) {
                log_error(logger, "No se pudo enviar la syscall de Mutex: nombre inválido - PID: %u", contexto->pid);
                return false;
            }

            t_msg_tipo codigo_mensaje;
            const char* nombre_syscall;

            switch (instruccion->opcode) {
                case MUTEX_CREATE:
                    codigo_mensaje = MSG_MUTEX_CREATE;
                    nombre_syscall = "MUTEX_CREATE";
                    break;

                case MUTEX_LOCK:
                    codigo_mensaje = MSG_MUTEX_LOCK;
                    nombre_syscall = "MUTEX_LOCK";
                    break;

                case MUTEX_UNLOCK:
                    codigo_mensaje = MSG_MUTEX_UNLOCK;
                    nombre_syscall = "MUTEX_UNLOCK";
                    break;

                default:
                    log_error(logger, "Opcode de Mutex inesperado");
                    return false;
            }

            t_paquete* paquete = paquete_create(codigo_mensaje);

            buffer_add_uint32(paquete->buffer, contexto->pid);
            buffer_add_string(paquete->buffer, instruccion->nombre_mutex);

            paquete_enviar(paquete, conexion_k_scheduler);
            paquete_destroy(paquete);

            log_info(logger, "Syscall %s enviada al Kernel Scheduler - PID: %u - Mutex: %s", nombre_syscall, contexto->pid, instruccion->nombre_mutex);

            return false;
        }

        case EXIT: {
            t_msg_tipo tipo = MSG_EXIT;

            send(conexion_k_scheduler, &tipo, sizeof(t_msg_tipo), 0);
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