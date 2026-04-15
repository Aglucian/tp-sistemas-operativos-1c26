#include <utils/utilidades.h>

t_config *aConfig;
t_log *logger;

int cpu_fd;
int kernel_scheduler_fd;
int kernel_memory_stick_fd;
int swap_fd;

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

        //---------------------
        cpu_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_CPU"));
        if (cpu_fd){
            log_info(logger, "El servidor esta escuchando CPU's");
        }
        int cpu_conexion_fd = escucharPuerto(cpu_fd);
        if (cpu_conexion_fd){
            log_info(logger, "El servidor se conecto con la CPU");
        }

        //---------------------

        kernel_scheduler_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_SCHEDULER"));
        if (kernel_scheduler_fd){
            log_info(logger, "El servidor esta escuchando kernel scheduler");
        }
        int kernel_scheduler_conexion_fd = escucharPuerto(kernel_scheduler_fd);
        if (kernel_scheduler_conexion_fd){
            log_info(logger, "El servidor se conecto con kernel scheduler");
        }
        //---------------------
        kernel_memory_stick_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_MEMORY_STICK"));
        if (kernel_memory_stick_fd){
            log_info(logger, "El servidor esta escuchando memory stick's");
        }
        int kernel_memory_stick_conexion_fd = escucharPuerto(kernel_memory_stick_fd);
        if (kernel_memory_stick_conexion_fd){
            log_info(logger, "El servidor se conecto con memory stick");
        }
        //---------------------
        swap_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_SWAP"));
        if (swap_fd){
            log_info(logger, "El servidor esta escuchando swap");
        }
        int swap_conexion_fd = escucharPuerto(swap_fd);
        if (swap_conexion_fd){
            log_info(logger, "El servidor se conecto con swap");
        }

        config_destroy(aConfig);
        log_destroy(logger);
        
    return 0;
}
