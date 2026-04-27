#include "inicializar_io.h"
#include "conexiones_io.h"

char* log_level_str = NULL;
char* ip_kernel_scheduler = NULL;
char* puerto_kernel_scheduler = NULL;

t_log* logger = NULL;
t_config* config = NULL;

int fd_kernel_scheduler = -1;
t_io_tipo io_tipo = IO_INVALID;

char* archivo_log = NULL;
char* nombre_log = NULL;

t_io_tipo parsear_tipo_io(const char* tipo_str) { // convierte el string recibido en su enum correspondiente.
    if (strcmp(tipo_str, "STDIN") == 0) 
        return IO_STDIN;
    if (strcmp(tipo_str, "STDOUT") == 0) 
        return IO_STDOUT;
    if (strcmp(tipo_str, "SLEEP") == 0) 
        return IO_SLEEP;
    return IO_INVALID;
}

static int cargar_configuracion(char* config_path) {
    config = config_create(config_path);

    if (config == NULL) {
        fprintf(stderr, "No se pudo leer el archivo de configuracion: %s\n", config_path);
        return -1;
    }

    log_level_str = config_get_string_value(config, "LOG_LEVEL");
    ip_kernel_scheduler = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    puerto_kernel_scheduler = config_get_string_value(config, "PUERTO_KERNEL_SCHEDULER");

    if (log_level_str == NULL || ip_kernel_scheduler == NULL || puerto_kernel_scheduler == NULL) {
        fprintf(stderr, "Faltan campos obligatorios en el archivo de configuracion\n");
        return -1;
    }
    return 0;
}

static int iniciar_logger_io(void) {

    switch (io_tipo) { // Define nombre y archivo de log según el tipo de IO (provisional) TENDRÍA QUE HABER UN LOG PARA CADA IO
        case IO_STDIN:
            archivo_log = "io_stdin.log";
            nombre_log = "STDIN";
            break;
        case IO_STDOUT:
            archivo_log = "io_stdout.log";
            nombre_log = "STDOUT";
            break;
        case IO_SLEEP:
            archivo_log = "io_sleep.log";
            nombre_log = "SLEEP";
            break;
        default:
            archivo_log = "io.log";
            nombre_log = "IO";
            break;
    }

    logger = log_create(archivo_log, nombre_log, true, log_level_from_string(log_level_str));
    
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el logger\n");
        return -1;
    }
    return 0;
}


int iniciar_io(char* config_path, char* tipo_str) {
    
    io_tipo = parsear_tipo_io(tipo_str);
    if (io_tipo == IO_INVALID) {
        fprintf(stderr, "Tipo de IO invalido: %s\n", tipo_str);
        return -1;
    }

    //CONFIGURACIÓN
    if (cargar_configuracion(config_path) != 0) {
        return -1;
    }

    //LOGGER
    if (iniciar_logger_io() != 0) {
        return -1;
    }

    //CONECCION CON KERNEL SCHEDULER
    if (conectar_a_kernel_scheduler() != 0) {
    log_error(logger, "No se pudo conectar a Kernel Scheduler");
    return -1;
    }
  
    log_info(logger, "## Conectado a Kernel Scheduler");
    return 0;
}


void finalizar_io(void) {
    if (fd_kernel_scheduler >= 0) {
        close(fd_kernel_scheduler);
        fd_kernel_scheduler = -1;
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