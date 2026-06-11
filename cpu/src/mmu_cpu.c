#include "mmu_cpu.h"

t_direccion_fisica traducir_direccion(t_contexto_ejecucion* contexto,uint32_t dir_logica,uint32_t bytes,uint32_t tam_max_segmento)
{
    t_direccion_fisica resultado;

    resultado.segmentation_fault = false;

    uint32_t numero_segmento = dir_logica / tam_max_segmento;

    uint32_t desplazamiento =dir_logica % tam_max_segmento;

    t_segmento* segmento = obtener_segmento(contexto, numero_segmento);
    
    if(segmento == NULL){
        resultado.segmentation_fault = true;
        return resultado;
    }

    if(desplazamiento + bytes > segmento->limite)
    {
        resultado.segmentation_fault = true;
        return resultado;
    }

    resultado.direccion_fisica = segmento->base + desplazamiento;

    return resultado;
}

void enviar_seg_fault(t_contexto_ejecucion* contexto) {

    t_paquete* paquete = paquete_create(MSG_SEG_FAULT);

    buffer_add_uint32(paquete->buffer, contexto->pid);

    paquete_enviar(paquete, conexion_k_scheduler);

    paquete_destroy(paquete);
}

t_segmento* obtener_segmento(t_contexto_ejecucion* contexto,uint32_t id_segmento){
    for(int i = 0; i < list_size(contexto->tabla_segmentos); i++) {

        t_segmento* segmento =
            list_get(contexto->tabla_segmentos, i);

        if(segmento->id == id_segmento) {
            return segmento;
        }
    }
    return NULL;
}