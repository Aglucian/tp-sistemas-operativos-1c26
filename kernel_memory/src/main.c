#include <utils/utilidades.h>

t_config *aConfig;
t_log* logger;

int cpu_fd;
int kernel_scheduler_conexion_fd;
int kernel_memory_stick_conexion_fd;
int swap_conexion_fd;

//PUERTO_CPU = 8000
//PUERTO_KERNEL_SCHEDULER = 8001
//PUERTO_KERNEL_MEMORY_STICK = 8002
//PUERTO_SWAP = 8003

int main(int argc, char* argv[]) {

        logger = crearLogger("tp_requiemSO.log", "log_kernel_memory", LOG_LEVEL_INFO);
        aConfig = crearArchivoConfig("kernel_memory.config");
        //---------------------
        conectarseConKerner_Scheduler();
        //---------------------
        conectarseConSwap();
        //---------------------
        conectarseConKernel_Memory_Stick();
        //---------------------
        cpu_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_CPU"));
        if (cpu_fd){
            log_info(logger, "El servidor esta escuchando CPU's");
        }
        int cpu_conexion_fd = escucharPuerto(cpu_fd);
        if (cpu_conexion_fd){
            log_info(logger, "El servidor se conecto con la CPU");
        }

        config_destroy(aConfig);
        log_destroy(logger);
        
    return 0;
}

t_log* crearLogger(char* archivoLog, char* nombreLog, t_log_level level){
    t_log* logg = log_create(archivoLog, nombreLog, 1, level); 
    if(logg){
        log_info(logg, "Se ha creado el log exitosamente");
        return logg;
    }else{
        return -1;
    }
}

t_config* crearArchivoConfig(char* rutaConfig){
    t_config* archivoConfiguracion = config_create(rutaConfig);
    if(archivoConfiguracion){
        log_info(logger, "Se ha creado el archivo de configuracion exitosamente");
        return archivoConfiguracion;
    }else{
        return -1;
   }
}

void conectarseConKerner_Scheduler(){
    int kernel_scheduler_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_SCHEDULER"));
    if (kernel_scheduler_fd){
        log_info(logger, "El servidor esta escuchando kernel scheduler");
    }
    kernel_scheduler_conexion_fd = escucharPuerto(kernel_scheduler_fd);
    if (kernel_scheduler_conexion_fd){
        log_info(logger, "El servidor se conecto con kernel scheduler");
    }else{
        log_info(logger, "ERROR no se pudo conectar con kernel scheduler");
        return -1;
    }
}

void conectarseConKernel_Memory_Stick(){
    int kernel_memory_stick_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_MEMORY_STICK"));
    if (kernel_memory_stick_fd){
        log_info(logger, "El servidor esta escuchando memory stick's");
    }
    kernel_memory_stick_conexion_fd = escucharPuerto(kernel_memory_stick_fd);
    if (kernel_memory_stick_conexion_fd){
        log_info(logger, "El servidor se conecto con memory stick");
    }else{
        log_info(logger, "ERROR, no se pudo conectar al kernel memory stick");
        return -1;
    }
}

void conectarseConSwap(){
    int swap_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_SWAP"));
    if (swap_fd){
        log_info(logger, "El servidor esta escuchando swap");
    }
    swap_conexion_fd = escucharPuerto(swap_fd);
    if (swap_conexion_fd){
        log_info(logger, "El servidor se conecto con swap");
    }
}