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

typedef struct {
    t_config_kernel_memory config;

    t_list* procesos;
    t_list* huecos_libres;
    t_list* memory_sticks;

    uint32_t tamanio_memoria_total;

    int socket_kernel_scheduler;
    int socket_swap;

    pthread_mutex_t mutex_procesos;
    pthread_mutex_t mutex_huecos;
    pthread_mutex_t mutex_memory_sticks;
} t_kernel_memory;

typedef struct {
    int socket;
    uint32_t tamanio;
    uint32_t base_global;
    pthread_mutex_t mutex_socket;
} t_memory_stick;


t_config_kernel_memory cargar_configuracion_memory(t_config* config);
t_config_kernel_memory config_kernel_memory;

int swap_conexion_fd;

uint32_t tamanio_swap_total;
uint32_t tamanio_bloque_swap;

t_config * aConfig;
t_log *logger;

int cpu_fd;

t_list* memory_sticks;
t_list* huecos_libres;
t_list* procesos;

uint32_t tamanio_memoria_total;

pthread_mutex_t mutex_memory_sticks;
pthread_mutex_t mutex_huecos;
pthread_mutex_t mutex_procesos;
pthread_mutex_t mutex_comunicacion_swap;
pthread_mutex_t mutex_bitmap_swap;
#endif
