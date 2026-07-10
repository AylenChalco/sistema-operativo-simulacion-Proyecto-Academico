#include "mmu_cpu.h"

t_direccion_fisica traducir_direccion(t_contexto_ejecucion* contexto,uint32_t dir_logica,uint32_t bytes,uint32_t tam_max_segmento)
{
    t_direccion_fisica resultado;

    resultado.segmentation_fault = false;

    uint32_t numero_segmento = dir_logica / tam_max_segmento;

    uint32_t desplazamiento =dir_logica % tam_max_segmento;

    t_segmento* segmento = obtener_segmento(contexto, numero_segmento);
    
    if(segmento == NULL){
        log_warning(logger, "## PID: %u - [SEG_FAULT] No existe el segmento %u", contexto->pid, numero_segmento);
        resultado.segmentation_fault = true;
        return resultado;
    }

    if(desplazamiento + bytes > segmento->limite)
    {
        log_warning(logger, "## PID: %u - [SEG_FAULT] Segmento %u - Desplazamiento: %u + Tamaño: %u > Límite: %u",
                    contexto->pid, numero_segmento, desplazamiento, bytes, segmento->limite);
        resultado.segmentation_fault = true;
        return resultado;
    }

    resultado.direccion_fisica = segmento->base + desplazamiento;

    return resultado;
}

void enviar_seg_fault(t_contexto_ejecucion* contexto) { //Lo cambio para que no se mande todo el paquete, ya que scheduler lo recibe con este formato(y era mucho quilombo cambiarlo en ks)
    t_msg_tipo tipo = MSG_SEG_FAULT;
    // Se envía el código de operación seguido directamente por el PID
    send(conexion_k_scheduler, &tipo, sizeof(t_msg_tipo), 0);
    send(conexion_k_scheduler, &(contexto->pid), sizeof(uint32_t), 0);
}

t_segmento* obtener_segmento(t_contexto_ejecucion* contexto,uint32_t id_segmento){
    for(int i = 0; i < list_size(contexto->tabla_segmentos); i++) {

        t_segmento* segmento = list_get(contexto->tabla_segmentos, i);

        if(segmento->id == id_segmento) {
            return segmento;
        }
    }
    return NULL;
}

t_stick_info* obtener_stick_por_direccion(uint32_t direccion_fisica)
{
    for(int i = 0; i < list_size(lista_sticks); i++)
    {
        t_stick_info* stick = list_get(lista_sticks, i);

        if(direccion_fisica >= stick->base &&
           direccion_fisica < stick->base + stick->tamanio)
        {
            return stick;
        }
    }

    return NULL;
}