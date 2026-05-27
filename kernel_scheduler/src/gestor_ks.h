#ifndef GESTOR_KS
#define GESTOR_KS

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h>
#include <stdint.h>
#include <commons/collections/list.h>
#include <commons/collections/queue.h>
#include <stdbool.h>
#include <unistd.h>
#include <stdint.h>
#include <sys/socket.h>
#include <string.h>
#include <commons/string.h>
#include <utils/serializacion.h>


extern t_log*    logger;
extern t_config* config;
extern int fd_kernel_memory;


#endif