#include "ciclo_cpu.h"

#define MOTIVO_FIN_QUANTUM 1

static bool scheduler_conectado = true;

bool solicitar_contexto_a_memory(uint32_t pid, t_contexto_ejecucion* contexto) {
    
    if (contexto == NULL) {
        log_error(logger, "## PID: %u - No se pudo solicitar el contexto: parámetro inválido", pid);
        return false;
    }

    // Se solicita a Kernel Memory el contexto correspondiente al PID.
    t_paquete* solicitud = paquete_create(MSG_SOLICITAR_CONTEXTO);

    buffer_add_uint32(solicitud->buffer, pid);

    paquete_enviar(solicitud, conexion_k_memory);
    paquete_destroy(solicitud);

    //Kernel Memory responde con un paquete MSG_OK o MSG_RECHAZADO.
    t_paquete* respuesta = paquete_recibir(conexion_k_memory);

    if (respuesta == NULL) {
        log_error(logger, "## PID: %u - Kernel Memory se desconectó al solicitar el contexto", pid);
        return false;
    }

    if (respuesta->codigo_operacion == MSG_RECHAZADO) {
        log_warning(logger, "[MEMORIA] PID: %u - Kernel Memory rechazó la solicitud de contexto", pid);
        paquete_destroy(respuesta);
        return false;
    }

    if (respuesta->codigo_operacion != MSG_OK) {
        log_error(logger, "## PID: %u - Respuesta inesperada de Kernel Memory: %u", pid, respuesta->codigo_operacion);
        paquete_destroy(respuesta);
        return false;
    }

    /*El contenido fijo del paquete contiene:
        - PID
        - PC
        - AX, BX, CX y DX
        - EAX, EBX, ECX y EDX
        - SI y DI
        - Cantidad de segmentos               */
    const uint32_t bytes_minimos = sizeof(uint32_t) + sizeof(uint32_t) + 4 * sizeof(uint8_t) + 6 * sizeof(uint32_t) + sizeof(uint32_t);

    if (respuesta->buffer == NULL || respuesta->buffer->size < bytes_minimos) {
        log_error(logger, "## PID: %u - Kernel Memory envió un contexto incompleto", pid);
        paquete_destroy(respuesta);
        return false;
    }

    uint32_t pid_contexto =
        buffer_read_uint32(respuesta->buffer);

    if (pid_contexto != pid) {
        log_error(logger, "## PID solicitado: %u - Kernel Memory devolvió el PID: %u", pid, pid_contexto);
        paquete_destroy(respuesta);
        return false;
    }

    t_registros_cpu registros = {0};

    // Los registros se leen en el mismo orden en que Kernel Memory los envió.
    registros.REG_PC = buffer_read_uint32(respuesta->buffer);
    registros.REG_AX = buffer_read_uint8(respuesta->buffer);
    registros.REG_BX = buffer_read_uint8(respuesta->buffer);
    registros.REG_CX = buffer_read_uint8(respuesta->buffer);
    registros.REG_DX = buffer_read_uint8(respuesta->buffer);
    registros.REG_EAX = buffer_read_uint32(respuesta->buffer);
    registros.REG_EBX = buffer_read_uint32(respuesta->buffer);
    registros.REG_ECX = buffer_read_uint32(respuesta->buffer);
    registros.REG_EDX = buffer_read_uint32(respuesta->buffer);
    registros.REG_SI = buffer_read_uint32(respuesta->buffer);
    registros.REG_DI = buffer_read_uint32(respuesta->buffer);

    uint32_t cantidad_segmentos = buffer_read_uint32(respuesta->buffer);

    uint32_t bytes_restantes = respuesta->buffer->size - respuesta->buffer->offset;

    uint32_t bytes_por_segmento = 3 * sizeof(uint32_t);

    if (cantidad_segmentos > bytes_restantes / bytes_por_segmento) {
        log_error(logger, "## PID: %u - Kernel Memory envió una tabla de segmentos incompleta", pid);
        paquete_destroy(respuesta);
        return false;
    }

    t_list* tabla_segmentos = list_create();

    if (tabla_segmentos == NULL) {
        log_error(logger, "## PID: %u - No se pudo crear la tabla de segmentos", pid);
        paquete_destroy(respuesta);
        return false;
    }

    for (uint32_t i = 0; i < cantidad_segmentos; i++) {
        t_segmento* segmento = malloc(sizeof(t_segmento));

        if (segmento == NULL) {
            log_error(logger, "## PID: %u - No se pudo reservar memoria para un segmento", pid);
            list_destroy_and_destroy_elements(tabla_segmentos, free);
            paquete_destroy(respuesta);
            return false;
        }

        segmento->id = buffer_read_uint32(respuesta->buffer);
        segmento->base = buffer_read_uint32(respuesta->buffer);
        segmento->limite = buffer_read_uint32(respuesta->buffer);

        list_add(tabla_segmentos, segmento);
    }

    contexto->pid = pid_contexto;
    contexto->registros = registros;
    contexto->tabla_segmentos = tabla_segmentos;

    paquete_destroy(respuesta);

    log_info(logger, "## PID: %u - Contexto recibido de Kernel Memory - Segmentos: %u", pid, cantidad_segmentos);

    return true;
}

void ejecutar_ciclo_cpu(char* ip_stick, uint32_t id_cpu) {

    log_info(logger, "## Inicio ciclo de ejecucion");

    while (scheduler_conectado) {

        //Variables necesarias
        
        t_msg_tipo tipo_mensaje;

        ssize_t bytes_recibidos = recv(conexion_k_scheduler, &tipo_mensaje, sizeof(tipo_mensaje), MSG_WAITALL);

        if (bytes_recibidos == 0) {
            log_warning(logger, "Kernel Scheduler desconectado");
            scheduler_conectado = false;
            break;
        }

        if (bytes_recibidos < 0) {
            if (errno == EINTR) continue;
            log_error(logger, "Error recibiendo un mensaje de Kernel Scheduler");
            scheduler_conectado = false;
            break;
        }

        if (bytes_recibidos != sizeof(tipo_mensaje)) {
            log_error(logger, "Se recibió un mensaje incompleto de Kernel Scheduler");
            scheduler_conectado = false;
            break;
        }
        
        switch(tipo_mensaje) {

            case MSG_SYSCALL_KERNEL:

                t_contexto_ejecucion contexto;
                uint32_t pid_recibido;

                //Recibe PID de Scheduler
                ssize_t bytes_pid = recv(conexion_k_scheduler, &(pid_recibido), sizeof(uint32_t), MSG_WAITALL);

                if (bytes_pid != sizeof(uint32_t)) {
                    log_error(logger, "No se pudo recibir correctamente el PID de Kernel Scheduler");
                    return;
                }

                //antes de ejecutar el proceso se incorporan los Memory Sticks conectados 
                if (!actualizar_lista_sticks(conexion_k_memory, ip_stick, id_cpu)) {
                    log_error(logger, "No se pudo actualizar la lista de Memory Sticks");
                    return;
                }
                
                if (!solicitar_contexto_a_memory(pid_recibido, &contexto)) {
                log_error(logger, "## PID: %u - No se pudo comenzar la ejecución porque no se obtuvo su contexto", pid_recibido);
                return;
                }

                //---------------------------------------------------------------//

                ejecutar_proceso(&contexto);

                log_info(logger, "## PID: %d - Finalizó ráfaga de ejecución en CPU", contexto.pid);

                list_destroy_and_destroy_elements(contexto.tabla_segmentos, free);

                break;
            
            case MSG_INTERRUPCION: {
                // Llega una interrupción "residual": el timer de quantum del Scheduler
                // la mandó justo antes de enterarse de que el proceso ya se autobloqueó
                // por syscall (SLEEP/STDIN/STDOUT/MEM_ALLOC/etc). Es una carrera esperable
                 // y no indica corrupción de protocolo: se descarta sin más acción.
                log_warning(logger, "Interrupción residual descartada (carrera con timer de quantum)");
                break;
            }

            default:

                log_warning(logger, "Mensaje de Scheduler desconocido. Tipo recibido: %u", tipo_mensaje);

                break;
        }
        
    }
}


void ejecutar_proceso(t_contexto_ejecucion* contexto) {

    bool ejecutando = true; //false en decode

    while(ejecutando) {

        log_info(logger, "## PID: %u - FETCH - Program Counter: %d",contexto->pid, contexto->registros.REG_PC);
        
        //FETCH
        char* instruccion = fetch(contexto);

        if(instruccion == NULL) {
            log_error(logger, "## PID: %u - Error en FETCH", contexto->pid);
            /*ejecutando = false;
            continue;*/
            break;
        }

        log_info(logger, "## PID: %u - Instruccion recibida: %s",contexto->pid, instruccion);

        //DECODE
        t_instruccion instruccion_decodeada = decode(instruccion);

        //EXECUTE 
        char* parametros = armar_parametros(instruccion_decodeada);
        log_info(logger, "## PID: %u - Ejecutando: %s - %s",
            contexto->pid,
            opcode_to_string(instruccion_decodeada.opcode),
            parametros);
        free(parametros);
        /*
        log_info(logger,
            "## PID: %d - Ejecutando: %s %s %s - %d %d",
            contexto->pid, 
            opcode_to_string(instruccion_decodeada.opcode), 
            registro_to_string(instruccion_decodeada.reg1),
            registro_to_string(instruccion_decodeada.reg2),
            instruccion_decodeada.valor1,
            instruccion_decodeada.valor2);*/

        bool llamada_sistema = es_syscall(instruccion_decodeada.opcode);

        if (llamada_sistema) {
            contexto->registros.REG_PC++;
            enviar_contexto_a_memory(contexto);//espera el MSG_OK de Kernel Memory, por lo que al retornar sabemos que el contexto ya fue guardado
        }

        bool hubo_segmentation_fault = false;
        bool incrementar_pc = execute(&instruccion_decodeada, contexto, &hubo_segmentation_fault);

        if (hubo_segmentation_fault) {
            log_error(logger, "[SEG_FAULT] PID: %u - Proceso finalizado por acceso invalido", contexto->pid);
            enviar_contexto_a_memory(contexto); // Se guarda el contexto antes de que el Scheduler finalice el proceso
            enviar_seg_fault(contexto);// Se informa al Scheduler para que finalice el proceso
            ejecutando = false;
        }

        // check_interrupt() 
        //log_info(logger, "Resultado de incremento: %d - Resultado de syscall: %d", incrementar_pc, llamada_sistema);

        if (!hubo_segmentation_fault && !llamada_sistema && incrementar_pc) {
            contexto->registros.REG_PC++;
        }

        if (hubo_segmentation_fault) {
            // La rafaga ya debe finalizar y no se deben revisar interrupciones
        }
        else if (llamada_sistema) {
            ejecutando = false;
        }
        else if (check_interrupt(contexto)) {
            log_warning(logger, "Cerrando ejecucion de proceso");
            ejecutando = false;
        }
        free(instruccion_decodeada.archivo);
        free(instruccion_decodeada.nombre_mutex);
        free(instruccion);
    }
}

bool check_interrupt(t_contexto_ejecucion* contexto) {
    t_msg_tipo tipo = 0;

    
    //primero se inspecciona el próximo mensaje sin retirarlo del socket para que check_interrupt no pueda consumir un mensaje destinado al ciclo principal.
    ssize_t bytes = recv(conexion_k_scheduler, &tipo, sizeof(tipo), MSG_PEEK | MSG_DONTWAIT);

    if (bytes < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return false;
        log_error(logger, "[SCHEDULER] Error revisando interrupciones");
        scheduler_conectado = false;
        return true;
    }

    if (bytes == 0) {
        log_warning(logger, "[SCHEDULER] Kernel Scheduler desconectado");
        scheduler_conectado = false;
        return true;
    }

    if (bytes < (ssize_t) sizeof(tipo)) return false;

    // Si el próximo mensaje no es una interrupción, se deja intacto para que lo reciba ejecutar_ciclo_cpu().
    if (tipo != MSG_INTERRUPCION) return false;

    //Ahora sí se retira del socket.
    bytes = recv(conexion_k_scheduler, &tipo, sizeof(tipo), MSG_WAITALL);

    if (bytes != sizeof(tipo)) {
        log_error(logger, "[SCHEDULER] No se pudo recibir la interrupción completa");

        scheduler_conectado = false;
        return true;
    }

    log_warning(logger, "## PID: %u - [DESALOJO] Interrupcion recibida", contexto->pid);

    enviar_contexto_a_memory(contexto);

    avisar_interrupcion_a_scheduler(contexto->pid, MOTIVO_FIN_QUANTUM);

    return true;
}

void enviar_contexto_a_memory(t_contexto_ejecucion* contexto) {
    if (contexto == NULL) {
        log_error(logger,"No se pudo actualizar el contexto: contexto inválido");
        return;
    }

    t_paquete* paquete = paquete_create(MSG_ACTUALIZAR_CONTEXTO);

    buffer_add_uint32(paquete->buffer, contexto->pid);

    // Los registros se serializan individualmente para evitar padding.
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_PC);
    buffer_add_uint8(paquete->buffer,contexto->registros.REG_AX);
    buffer_add_uint8(paquete->buffer, contexto->registros.REG_BX);
    buffer_add_uint8(paquete->buffer, contexto->registros.REG_CX);
    buffer_add_uint8(paquete->buffer, contexto->registros.REG_DX);
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_EAX);
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_EBX);
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_ECX);
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_EDX);
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_SI);
    buffer_add_uint32(paquete->buffer, contexto->registros.REG_DI);

    paquete_enviar(paquete, conexion_k_memory);
    paquete_destroy(paquete);

    t_msg_tipo respuesta;

    ssize_t bytes_recibidos = recv(conexion_k_memory, &respuesta, sizeof(t_msg_tipo), MSG_WAITALL);

    if (bytes_recibidos != sizeof(t_msg_tipo)) {
        log_error(logger, "Kernel Memory se desconectó al actualizar el contexto");
        return;
    }

    if (respuesta != MSG_OK) {
        log_error(logger, "Kernel Memory no confirmo la actualizacion del contexto");
        return;
    }

    log_warning(logger, "[MEMORIA] PID: %u - Kernel Memory confirmo la actualizacion del contexto", contexto->pid);
}

void avisar_interrupcion_a_scheduler(uint32_t pid, uint32_t motivo) {
    t_msg_tipo tipo = MSG_INTERRUPCION;

    send(conexion_k_scheduler, &tipo, sizeof(t_msg_tipo), 0);
    send(conexion_k_scheduler, &pid, sizeof(uint32_t), 0);
    send(conexion_k_scheduler, &motivo, sizeof(uint32_t), 0);

    log_warning(logger, "[SCHEDULER] PID: %u - [DESALOJO] Aviso de desalojo enviado - Motivo: %u", pid, motivo);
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

// FUNCIONES AUXILIARES PARA LOGS

char* armar_parametros(t_instruccion i) {
    char buffer[256] = "";

    switch (i.opcode) {
        case SET:
        case JNZ:
            snprintf(buffer, sizeof(buffer), "%s %u", registro_to_string(i.reg1), i.valor1);
            break;

        case SUM:
        case SUB:
        case STDIN:
        case STDOUT:
            snprintf(buffer, sizeof(buffer), "%s %s", registro_to_string(i.reg1), registro_to_string(i.reg2));
            break;

        case MOV_IN:
        case MOV_OUT:
        case COPY_MEM:
            snprintf(buffer, sizeof(buffer), "%s", registro_to_string(i.reg1));
            break;

        case SLEEP:
            snprintf(buffer, sizeof(buffer), "%u", i.valor1);
            break;

        case MEM_ALLOC:
            snprintf(buffer, sizeof(buffer), "%u %u", i.valor1, i.valor2);
            break;

        case MEM_FREE:
            snprintf(buffer, sizeof(buffer), "%u", i.valor1);
            break;

        case MUTEX_CREATE:
        case MUTEX_LOCK:
        case MUTEX_UNLOCK:
            snprintf(buffer, sizeof(buffer), "%s", i.nombre_mutex ? i.nombre_mutex : "");
            break;

        case INIT_PROC:
            snprintf(buffer, sizeof(buffer), "%s %u", i.archivo ? i.archivo : "", i.valor1);
            break;

        case NOOP:
        case EXIT:
        default:
            buffer[0] = '\0';
            break;
    }

    return strdup(buffer);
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



