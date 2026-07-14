#ifndef KERNEL_MEMORY_H_
#define KERNEL_MEMORY_H_

#include <utils/herramientas.h>

typedef struct 
{
    char* log_level;
    int segment_max_size;
    char* allocation_strategy;
    int instruction_delay;
    int compaction_delay;
    char* scripts_basepath;
    char* ip;
    char* puerto_cpu;
    char* puerto_kernel_scheduler;
    char* puerto_memory_stick;
    char* puerto_swap;
} t_config_kernel_memory;


t_config_kernel_memory cargar_configuracion_memory(t_config* config);
t_config_kernel_memory config_kernel_memory;
t_config * aConfig;
t_log *logger;

void atender_peticion_cpu(int cod_op, int socket_actual, t_log* logger);
void atender_peticion_kernel_scheduler(int cod_op, int socket_actual, t_log* logger);

#endif
