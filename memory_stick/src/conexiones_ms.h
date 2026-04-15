#ifndef CONEXIONES_MS_H
#define CONEXIONES_MS_H

#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h> 
#include <utils/protocolo.h>

// función que atiende cada CPU
void* atender_cpu(void* fd_ptr);


#endif