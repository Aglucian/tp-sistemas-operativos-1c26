#ifndef KERNEL_SCHEDULER_H_
#define KERNEL_SCHEDULER_H_

#include <utils/hello.h>
#include <utils/herramientas.h>
#include <utils/utilidades.h>
#include <utils/socket.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <semaphore.h>

typedef struct main
{
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* puerto_io;
    char* puerto_cpu;
    char* log_level;
    char* planification_algorithm;
    char** queues_algorithms;
    int queues_quantity;
    int rr_quantum;
    bool queue_preemption;
    int suspension_timeout;
} t_config_kernel_scheduler;

t_config_kernel_scheduler cargar_configuracion(t_config*);
char* aumentarPuertoEnValor (char* puerto, int valor);

#endif
