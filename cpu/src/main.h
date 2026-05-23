#ifndef CPU_H_
#define CPU_H_

#include <utils/herramientas.h>
#include <utils/socket.h>
#include <utils/hello.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/syscall.h>    
#include <stdlib.h>
#include <stdio.h>


typedef struct 
{
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* puerto_fin_kernel_memory;
    char* ip_kernel_scheduler;
    char* puerto_kernel_scheduler;
    char* puerto_fin_kernel_scheduler;
    char* ip_memory_stick;
    char* puerto_memory_stick;
    char* puerto_fin_memory_stick;
    char* log_level;
}t_config_cpu;

t_config_cpu cargar_configuracion(t_config*);
int iniciar_conexion_cpu(char*ip,char*puerto,char*puerto_fin,t_log* logger);
void* conexion(char* ip, char* puerto, t_log* logger,char* modulo);

#endif /* CPU_H_ */