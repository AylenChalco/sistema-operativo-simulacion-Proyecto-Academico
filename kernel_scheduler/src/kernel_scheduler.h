// kernel_scheduler/src/kernel_scheduler.h
#ifndef KERNEL_SCHEDULER_H
#define KERNEL_SCHEDULER_H

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h>
#include "conexiones_ks.h"
#include "mutex.h"

extern t_log*    logger;
extern t_config* config;
extern int fd_kernel_memory;

#endif