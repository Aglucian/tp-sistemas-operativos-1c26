#include "utils.h"

t_config_kernel_memory config_kernel_memory;

int swap_conexion_fd = -1;

uint32_t tamanio_swap_total;
uint32_t tamanio_bloque_swap;

t_config* aConfig;
t_log* logger;

int cpu_fd;

t_list* memory_sticks;
t_list* huecos_libres;
t_list* procesos;
t_list* cpus_conectadas;

uint32_t tamanio_memoria_total;

pthread_mutex_t mutex_memory_sticks;
pthread_mutex_t mutex_huecos;
pthread_mutex_t mutex_procesos;
pthread_mutex_t mutex_comunicacion_swap;
pthread_mutex_t mutex_bitmap_swap;
pthread_mutex_t mutex_operaciones_memoria;
pthread_mutex_t mutex_cpus_conectadas;



t_config_kernel_memory cargar_configuracion_memory(t_config* config) {
    t_config_kernel_memory config_kernel_memory;

    config_kernel_memory.log_level = config_get_string_value(config, "LOG_LEVEL");
    config_kernel_memory.allocation_strategy = config_get_string_value(config, "ALLOCATION_STRATEGY");
    config_kernel_memory.scripts_basepath = config_get_string_value(config, "SCRIPTS_BASEPATH");
    config_kernel_memory.ip = config_get_string_value(config, "IP");
    config_kernel_memory.puerto_cpu = config_get_string_value(config, "PUERTO_CPU");
    config_kernel_memory.puerto_kernel_scheduler = config_get_string_value(config, "PUERTO_KERNEL_SCHEDULER");
    config_kernel_memory.puerto_memory_stick = config_get_string_value(config, "PUERTO_MEMORY_STICK");
    config_kernel_memory.puerto_swap = config_get_string_value(config, "PUERTO_SWAP");
    config_kernel_memory.segment_max_size = config_get_int_value(config, "SEGMENT_MAX_SIZE");
    config_kernel_memory.instruction_delay = config_get_int_value(config, "INSTRUCTION_DELAY");
    config_kernel_memory.compaction_delay = config_get_int_value(config, "COMPACTION_DELAY");

    return config_kernel_memory;
}

void inicializar_estructuras_kernel_memory() {

    memory_sticks = list_create();
    huecos_libres = list_create();
    procesos = list_create();
    cpus_conectadas = list_create();

    tamanio_memoria_total = 0;

    pthread_mutex_init(&mutex_memory_sticks, NULL);
    pthread_mutex_init(&mutex_huecos, NULL);
    pthread_mutex_init(&mutex_procesos, NULL);
    pthread_mutex_init(&mutex_comunicacion_swap, NULL);
    pthread_mutex_init(&mutex_bitmap_swap, NULL);
    pthread_mutex_init(&mutex_operaciones_memoria, NULL);
    pthread_mutex_init(&mutex_cpus_conectadas, NULL);
}
