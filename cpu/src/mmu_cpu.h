#ifndef MMU_CPU_H
#define MMU_CPU_H

#include "gestor_cpu.h"
/*
#define TAM_MAX_SEGMENTO 100 //ESTO DEBERIA RECIBIRSE DE K MEMORY, O ESTAR EN EL CONFIG? 
Respuesta: se tiene que recibir del KM (ya está implementado y todo este comentario puede ser borrado sin problema)
*/
t_direccion_fisica traducir_direccion(t_contexto_ejecucion* contexto,uint32_t dir_logica,uint32_t bytes,uint32_t tam_max_segmento);
void enviar_seg_fault(t_contexto_ejecucion* contexto);
t_segmento* obtener_segmento(t_contexto_ejecucion* contexto,uint32_t id_segmento);
t_stick_info* obtener_stick_por_direccion(uint32_t direccion_fisica);

#endif