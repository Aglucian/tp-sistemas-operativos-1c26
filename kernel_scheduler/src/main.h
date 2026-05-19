#ifndef KERNEL_SCHEDULER_H_
#define KERNEL_SCHEDULER_H_

#include <utils/hello.h>
#include <utils/herramientas.h>
#include <utils/socket.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct main
{
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* ip_io;
    char* puerto_io;
    char* ip_cpu;
    char* puerto_cpu;
    char* log_level;
} t_config_kernel_scheduler;

t_config_kernel_scheduler cargar_configuracion(t_config*);
void* esperarCpu(char* puerto_inicial, char* puerto, char* tipo_conexion, t_log* logger, pthread_t* hilo_cpu);
char* aumentarPuertoEnValor (char* puerto, int valor);

#endif
