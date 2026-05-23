#include <utils/hello.h>
#include <utils/socket.h>
#include "utils.h"

t_config *config;
t_log *logger;

pthread_t cpu;
pthread_t kernel_scheduler;
pthread_t memory_stick;
pthread_t swap;

// Prototipos para manejar a cada cliente de multiples conexiones
void* atender_cliente_memory_stick(void* arg);
void* atender_cliente_cpu(void* arg);

int main(int argc, char* argv[]) {
        logger = log_create("tp_requiemSO.log", "log_kernel_memory", 1, LOG_LEVEL_INFO); 
        if(logger){
            log_info(logger, "Se ha creado el log exitosamente");
        }else{
            return -1;
        }
        config = config_create("kernel_memory.config");
        if(config){
            log_info(logger, "Se ha creado el archivo de configuracion exitosamente");
        }else{
            log_destroy(logger);
            return -1;
        }

        t_config_kernel_memory config_kernel_memory = cargar_configuracion_memory(config);

        // servidor cpu
        char* puerto_cpu = config_kernel_memory.puerto_cpu;
        iniciar_servidor(puerto_cpu, "CPU", logger, &cpu, atender_cpu);
        log_info(logger, "El servidor esta escuchando CPU's en hilos");

        // servidor kernel scheduler
        char* puerto_scheduler = config_kernel_memory.puerto_kernel_scheduler;
        iniciar_servidor(puerto_scheduler, "KERNEL_SCHEDULER", logger, &kernel_scheduler, atender_peticion_kernel_scheduler);
        log_info(logger, "El servidor esta escuchando kernel scheduler en hilos");
        
        // servidor memory stick
        char* puerto_ms = config_kernel_memory.puerto_memory_stick;
        iniciar_servidor(puerto_ms, "KERNEL_MEMORY_STICK", logger, &memory_stick, atender_memory_stick);
        log_info(logger, "El servidor esta escuchando memory stick's en hilos");

        // servidor swap
        char* puerto_swap = config_kernel_memory.puerto_swap;
        iniciar_servidor(puerto_swap, "SWAP", logger, &swap, atender_peticion_swap);
        log_info(logger, "El servidor esta escuchando swap en hilos");


        pthread_join(cpu, NULL);
        pthread_join(kernel_scheduler, NULL);
        pthread_join(memory_stick, NULL);
        pthread_join(swap, NULL);

        terminar_programa(-1, logger, config);
        
    return 0;
}




