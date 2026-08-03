#ifndef KERNEL_MEMORY_H_
#define KERNEL_MEMORY_H_

#include <utils/herramientas.h>
#include <utils/socket.h>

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
    t_list* cpus_conectadas;

    uint32_t tamanio_memoria_total;

    int socket_kernel_scheduler;
    int socket_swap;

    pthread_mutex_t mutex_procesos;
    pthread_mutex_t mutex_huecos;
    pthread_mutex_t mutex_memory_sticks;
    pthread_mutex_t mutex_cpus_conectadas;
} t_kernel_memory;

typedef struct {
    int socket;
    uint32_t tamanio;
    uint32_t puerto_cpus;
    uint32_t base_global;
    bool disponible;
    pthread_mutex_t mutex_socket;
} t_memory_stick;


t_config_kernel_memory cargar_configuracion_memory(t_config* config);
void inicializar_estructuras_kernel_memory(void);

extern t_config_kernel_memory config_kernel_memory;

extern int swap_conexion_fd;

extern uint32_t tamanio_swap_total;
extern uint32_t tamanio_bloque_swap;

extern t_config* aConfig;
extern t_log* logger;

extern int cpu_fd;

extern t_list* memory_sticks;
extern t_list* huecos_libres;
extern t_list* procesos;
extern t_list* cpus_conectadas;

extern uint32_t tamanio_memoria_total;

extern pthread_mutex_t mutex_memory_sticks;
extern pthread_mutex_t mutex_huecos;
extern pthread_mutex_t mutex_procesos;
extern pthread_mutex_t mutex_comunicacion_swap;
extern pthread_mutex_t mutex_bitmap_swap;
extern pthread_mutex_t mutex_operaciones_memoria;
extern pthread_mutex_t mutex_cpus_conectadas;
#endif
