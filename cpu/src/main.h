#ifndef CPU_H_
#define CPU_H_

#include "comunicacion.h"
#include "instrucciones.h"
#include <utils/herramientas.h>
#include <utils/socket.h>
#include <utils/hello.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/syscall.h>

// Estructura de configuracion de CPU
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
    int   segment_max_size;
} t_config_cpu;

t_config_cpu cargar_configuracion(t_config* config);

#endif /* CPU_H_ */
