#include "conexiones_cpu.h"

//CONEXION KERNEL Y MEMORY
static int conectar_y_handshake_generico(char* ip, char* puerto, char* nombre_modulo) {

    //CREA CONEXION
    int conexion = crear_conexion(ip, puerto);

    //VALIDAR CONEXION
    if (conexion < 0) {
        log_error(logger, "## Fallo conexion a %s en %s:%s", nombre_modulo, ip, puerto);
        return -1;
    }
    
    //ENVIA HANDSHAKE Y VALIDA ENVIO
    
    if (enviar_handshake(conexion, MSG_HANDSHAKE_CPU, logger, nombre_modulo) < 0) {
        //close(conexion);
        return -1;
    }
    
    //EL MODULO RECEPTOR CONFIRMA QUE LE LLEGO EL HANDSHAKE
    t_msg_tipo respuesta;

    if (recibir_confirmacion(conexion, &respuesta, logger, nombre_modulo) < 0) {
        //close(fd);
        return -1;
    }   

    log_info(logger, "## Conexion establecida con %s", nombre_modulo);

    return conexion;

}
//KERNEL SCHEDULER
int conectar_y_handshake_scheduler(char* ip, char* puerto) {
    return conectar_y_handshake_generico(ip, puerto, "KERNEL SCHEDULER");
    }
//KERNEL MEMORY
int conectar_y_handshake_memory(char* ip, char* puerto) {
    return conectar_y_handshake_generico(ip, puerto, "KERNEL MEMORY");
    }

//Cierra todas las conexiones
void cerrar_conexiones(){
    if (conexion_k_scheduler != -1) {
        close(conexion_k_scheduler);
        log_info(logger, "## Conexion Kernel Scheduler cerrada");
    }

    if (conexion_k_memory != -1) {
        close(conexion_k_memory);
        log_info(logger, "## Conexion Kernel Memory cerrada");
    }

    cerrar_conexiones_sticks(lista_sticks);

} 

// Funciones para MEMORY STICKS

/*
 * lista_sticks contiene TODAS las Memory Sticks registradas en Kernel Memory.
 *
 * Cada elemento de la lista es un t_stick_info:
 *
 * typedef struct {
 *     char* puerto;      // Puerto donde escucha la Memory Stick
 *     uint32_t base;     // Base global asignada por Kernel Memory
 *     uint32_t tamanio;  // Tamaño de la Memory Stick
 *     int fd;            // Socket CPU <-> Stick
 * } t_stick_info;
 *
 * La CPU recibe esta información desde Kernel Memory mediante
 * MSG_LISTA_STICKS y luego establece una conexión directa con cada Stick.
 */


//Recibe lista de Sticks disponibles del Memory tras la conexion
t_list* solicitar_lista_sticks(int fd_kernel_memory) {

    t_paquete* pedido = paquete_create(MSG_SOLICITAR_LISTA_STICKS);
    paquete_enviar(pedido, fd_kernel_memory);
    paquete_destroy(pedido);

    t_paquete* respuesta = paquete_recibir(fd_kernel_memory);

    if (respuesta == NULL) {
        log_error(logger, "No se pudo recibir la lista de Memory Sticks");
        return NULL;
    }

    if (respuesta->codigo_operacion != MSG_LISTA_STICKS) {
        log_error(logger, "Respuesta inesperada al pedir lista de sticks: %u", respuesta->codigo_operacion);
        paquete_destroy(respuesta);
        return NULL;
    }

    uint32_t cantidad_sticks = buffer_read_uint32(respuesta->buffer);

    t_list* lista_sticks = list_create();

    for (uint32_t i = 0; i < cantidad_sticks; i++) {
        char* puerto = buffer_read_string(respuesta->buffer);
        uint32_t base_global = buffer_read_uint32(respuesta->buffer);
        uint32_t tamanio = buffer_read_uint32(respuesta->buffer);

        t_stick_info* stick = malloc(sizeof(t_stick_info));
        stick->puerto = puerto;
        stick->base = base_global;
        stick->tamanio = tamanio;
        stick->fd = -1;

        /*Formato de stick guardada en CPU
          fd: ?? Se agrega cuando conecta
          puerto
          base
          tamanio*/

        list_add(lista_sticks, stick);
    }

    paquete_destroy(respuesta);

    log_info(logger, "## Lista de Memory Sticks recibida - Cantidad: %u", cantidad_sticks);
    

    return lista_sticks;
}

bool actualizar_lista_sticks(int fd_kernel_memory, char* ip_stick, uint32_t id_cpu) {
    t_list* lista_recibida = solicitar_lista_sticks(fd_kernel_memory);

    if (lista_recibida == NULL) return false;

    bool actualizacion_correcta = true;

    while (list_size(lista_recibida) > 0) {
        t_stick_info* nueva_stick = list_remove(lista_recibida, 0);

        bool ya_conectada = false;

        //la base global identifica la posición de la Stick dentro de la memoria física total
        for (int i = 0; i < list_size(lista_sticks); i++) {
            t_stick_info* stick_actual = list_get(lista_sticks, i);

            if (stick_actual->base == nueva_stick->base) {
                ya_conectada = true;
                break;
            }
        }

        if (ya_conectada) {
            free(nueva_stick->puerto);
            free(nueva_stick);
            continue;
        }

        if (conectar_memory_stick(nueva_stick, ip_stick) < 0) {
            log_error(logger, "No se pudo conectar a la nueva Memory Stick en puerto %s", nueva_stick->puerto);
            free(nueva_stick->puerto);
            free(nueva_stick);

            actualizacion_correcta = false;
            continue;
        }

        enviar_id(id_cpu, nueva_stick->fd, "MEMORY STICK");

        list_add(lista_sticks, nueva_stick);

        log_info(logger, "## Nueva Memory Stick agregada - Puerto: %s - Base: %u - Tamaño: %u", nueva_stick->puerto, nueva_stick->base, nueva_stick->tamanio);
    }

    list_destroy(lista_recibida);

    return actualizacion_correcta;
}

//ACLARACION: Despues la ip stick sera propia de cada config stick
bool conectar_todas_las_sticks(t_list* lista_sticks, char* ip_stick, int id_cpu) {

    for (int i = 0; i < list_size(lista_sticks); i++) {
        t_stick_info* stick = list_get(lista_sticks, i);

        //Conectar con al STICK
        int fd = conectar_memory_stick(stick, ip_stick);

        if (fd < 0) {
            log_error(logger, "No se pudo conectar al Memory Stick en puerto %s", stick->puerto);
            return false;
        }

        //Enviar el ID de este CPU al stick
        enviar_id(id_cpu, fd, "MEMORY STICK");
    }

    return true;
}


int conectar_memory_stick(t_stick_info* stick, char* ip_stick) { 

    int conexion = crear_conexion(ip_stick, stick->puerto);

    if(conexion < 0) {
        log_error(logger, "Fallo conexion a Memory Stick - Puerto: %s", stick->puerto);
        //Si una sola conexion con stick falla, cierro TODO 
        return -1;
    }

    log_info(logger, "Enviando handshake a Memory Stick - Puerto: %s", stick->puerto); //Sacar despues

    if(enviar_handshake(conexion, MSG_HANDSHAKE_CPU, logger, "MEMORY STICK") < 0) {
        close(conexion);
        return -1;
    }

    t_msg_tipo respuesta;

    if(recibir_confirmacion(conexion,&respuesta,logger,"MEMORY STICK") < 0) {
        close(conexion);
        return -1;
    }

    stick->fd = conexion;

    log_info(logger,"## Conectado a Memory Stick - FD: %d - Puerto: %s - Base: %u - Tamaño: %u",
             stick->fd,
             stick->puerto,
             stick->base,
             stick->tamanio);

    return conexion;
}


void cerrar_conexiones_sticks(t_list* lista_sticks) {
    if (lista_sticks == NULL) return;

    for (int i = 0; i < list_size(lista_sticks); i++) {
        t_stick_info* stick = list_get(lista_sticks, i);
        if (stick->fd > 0) {
            log_info(logger, "## Conexion Memory Stick FD - %u cerrada", stick->fd );
            close(stick->fd);
        }
    }
}

void enviar_id(uint32_t id, int socket, char* nombre_modulo){
    if (send(socket, &id, sizeof(id), 0) <= 0) {
        log_error(logger, "Error de Envio de ID %d a %s ", id, nombre_modulo );
        exit(EXIT_FAILURE);
    }
}

bool solicitar_tamanio_maximo_segmento(int fd_kernel_memory, uint32_t* tamanio) {
    if (tamanio == NULL) {
        log_error(logger, "No se pudo guardar el tamaño máximo de segmento");
        return false;
    }

    t_paquete* pedido =
        paquete_create(MSG_SOLICITAR_TAMANIO_MAX_SEGMENTO);

    paquete_enviar(pedido, fd_kernel_memory);
    paquete_destroy(pedido);

    t_paquete* respuesta = paquete_recibir(fd_kernel_memory);

    if (respuesta == NULL) {
        log_error(logger, "Kernel Memory se desconectó al solicitar SEGMENT_MAX_SIZE");
        return false;
    }

    if (respuesta->codigo_operacion != MSG_TAMANIO_MAX_SEGMENTO || respuesta->buffer == NULL || respuesta->buffer->size < sizeof(uint32_t)) {
        log_error(logger, "Respuesta inválida al solicitar SEGMENT_MAX_SIZE");
        paquete_destroy(respuesta);
        return false;
    }

    *tamanio = buffer_read_uint32(respuesta->buffer);

    paquete_destroy(respuesta);

    if (*tamanio == 0) {
        log_error(logger, "SEGMENT_MAX_SIZE no puede ser cero");
        return false;
    }

    log_info(logger, "## Tamaño máximo de segmento recibido: %u bytes", *tamanio);

    return true;
}