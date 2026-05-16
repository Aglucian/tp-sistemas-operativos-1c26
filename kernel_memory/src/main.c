//#include <utils/utilidades.h>
#include "main.h"

t_config *config;
t_log *logger;

pthread_t cpu;
pthread_t kernel_scheduler;
pthread_t memory_stick;
pthread_t swap;

//PUERTO_CPU = 8000
//PUERTO_KERNEL_SCHEDULER = 8001
//PUERTO_KERNEL_MEMORY_STICK = 8002
//PUERTO_SWAP = 8003

int main(int argc, char* argv[]) {
        logger = log_create("tp_requiemSO.log", "log_kernel_memory", 1, LOG_LEVEL_INFO); 
        if(logger){
            log_info(logger, "Se ha creado el log exitosamente");
        }else{
            return -1;
        }
        aConfig = config_create("kernel_memory.config");
        if(aConfig){
            log_info(logger, "Se ha creado el archivo de configuracion exitosamente");
        }else{
            return -1;
        }

        // servidor cpu
        char* puerto_cpu = config_kernel_memory.puerto_cpu;
        iniciar_servidor(puerto_cpu, "CPU", logger, &cpu);
        log_info(logger, "El servidor esta escuchando CPU's en hilos");

        // servidor kernel scheduler
        char* puerto_scheduler = config_kernel_memory.puerto_kernel_scheduler;
        iniciar_servidor(puerto_scheduler, "KERNEL_SCHEDULER", logger, &kernel_scheduler);
        log_info(logger, "El servidor esta escuchando kernel scheduler en hilos");
        
        // servidor memory stick
        char* puerto_ms = config_kernel_memory.puerto_memory_stick;
        iniciar_servidor(puerto_ms, "KERNEL_MEMORY_STICK", logger, &memory_stick);
        log_info(logger, "El servidor esta escuchando memory stick's en hilos");

        // servidor swap
        char* puerto_swap = config_kernel_memory.puerto_swap;
        iniciar_servidor(puerto_swap, "SWAP", logger, &swap);
        log_info(logger, "El servidor esta escuchando swap en hilos");


        pthread_join(cpu, NULL);
        pthread_join(kernel_scheduler, NULL);
        pthread_join(memory_stick, NULL);
        pthread_join(swap, NULL);

        terminar_programa(-1, logger, config);
        
    return 0;
}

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

    return config_memory;
}


