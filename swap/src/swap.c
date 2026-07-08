#include "swap.h"

int iniciar_swap(char* config_path) {
    // === Config ===
    config = config_create(config_path);
    if (config == NULL) return -1;

    log_level = config_get_string_value(config, "LOG_LEVEL");
    ip = config_get_string_value(config, "IP_KERNEL_MEMORY");
    puerto = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");
    path = config_get_string_value(config, "SWAP_FILE_PATH");

    swap_file_size = config_get_int_value(config, "SWAP_FILE_SIZE");
    block_size = config_get_int_value(config, "BLOCK_SIZE");
    

    // === logger ===
    logger = log_create("swap.log", "SWAP", true, log_level_from_string(log_level));
    if (logger == NULL) return -1;


    // === Swap file ===
    fd_swap_file = open(path, O_CREAT | O_RDWR, 0644); //syscall que abre el archivo del path y devuelve su fd
    if (fd_swap_file < 0) return -1;

    if (ftruncate(fd_swap_file, swap_file_size) != 0) return -1; //Establece el tamaño del swap file


    // === Conexión a kernel memory ====
    fd_kernel_memory = crear_conexion(ip, puerto);
    if (fd_kernel_memory < 0) return -1;

    //Enviando handshake a Kernel Memory
    t_msg_tipo handshake = MSG_HANDSHAKE_SWAP;
    if (enviar_handshake(fd_kernel_memory, handshake, logger, "KERNEL MEMORY") < 0) {
        log_error(logger, "No se pudo enviar la informacion inicial a Kernel Memory");
        return -1;
    }

    //Recibiendo Handshake de Kernel Memory
    t_msg_tipo respuesta;

    if (recibir_confirmacion(fd_kernel_memory, &respuesta, logger, "KERNEL MEMORY") < 0) {
        log_error(logger, "No se pudo recibir el handshake de Kernel Memory");
        return -1;
    }

    //Enviando descripción del SWAP
    if (send(fd_kernel_memory, &block_size, sizeof(uint32_t), 0) <= 0 ||
        send(fd_kernel_memory, &swap_file_size, sizeof(uint32_t), 0) <= 0) {
        log_error(logger, "No se pudo enviar la metadata de SWAP");
        return -1;
    }

    log_info(logger, "## Conectado a Kernel Memory");
    return 0;
}


void esperar_peticiones_swap(void) {
    t_paquete* paquete;

    while ((paquete = paquete_recibir(fd_kernel_memory)) != NULL) {
        
        switch (paquete->codigo_operacion) {

            case MSG_MS_ESCRIBIR_DATOS: {
                // Recibir nro de bloque y contenido
                uint32_t nro_bloque = buffer_read_uint32(paquete->buffer);
                
                void* contenido = malloc(block_size);
                buffer_read(paquete->buffer, contenido, block_size);
                paquete_destroy(paquete);

                // Calcular offset en el archivo
                off_t offset = (off_t)nro_bloque * block_size;
                pwrite(fd_swap_file, contenido, block_size, offset);
                free(contenido);

                log_info(logger, "## Escritura del bloque: %u", nro_bloque);

                // Confirmar al KM
                t_paquete* resp = paquete_create(MSG_OK);
                paquete_enviar(resp, fd_kernel_memory);
                paquete_destroy(resp);
                break;
            }

            case MSG_MS_LEER_DATOS: {
                // Recibir nro de bloque
                uint32_t nro_bloque = buffer_read_uint32(paquete->buffer);
                paquete_destroy(paquete);

                // Leer del archivo
                void* contenido = malloc(block_size);
                pread(fd_swap_file, contenido, block_size, (off_t)nro_bloque * block_size);

                log_info(logger, "## Lectura del bloque: %u", nro_bloque);

                // Mandar contenido al KM
                t_paquete* resp = paquete_create(MSG_OK);
                buffer_add(resp->buffer, contenido, block_size);
                paquete_enviar(resp, fd_kernel_memory);
                paquete_destroy(resp);
                free(contenido);
                break;
            }

            default:
                log_warning(logger, "Mensaje desconocido: %u", paquete->codigo_operacion);
                paquete_destroy(paquete);
                break;
        }
    }

    log_warning(logger, "Kernel Memory cerro la conexion");

}


void finalizar_swap(void) {
    if (fd_kernel_memory >= 0) {
        close(fd_kernel_memory);
        fd_kernel_memory = -1;
    }

    if (fd_swap_file >= 0) {
        close(fd_swap_file);
        fd_swap_file = -1;
    }

    if (logger != NULL) {
        log_destroy(logger);
        logger = NULL;
    }

    if (config != NULL) {
        config_destroy(config);
        config = NULL;
    }
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Uso: %s [Archivo Config]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (iniciar_swap(argv[1]) != 0) {
        finalizar_swap();
        return EXIT_FAILURE;
    }

    esperar_peticiones_swap(); //Queda esperando por peticiones del Km

    finalizar_swap();
    return EXIT_SUCCESS;
}