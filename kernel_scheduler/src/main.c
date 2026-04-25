#include "main.h"

int main(int argc, char* argv[]) {

    saludar("kernel_scheduler");

    // Logs
    t_log* logger;
    logger = iniciar_logger("kernel_scheduler.log","kernel_scheduler");

    //config
    t_config* config;
    t_config_kernel_scheduler config_kernel_scheduler;
    config = iniciar_config("kernel_scheduler.config");
    config_kernel_scheduler = cargar_configuracion(config);

    // Conexiones

    //Kernel Memory
    int conexion_kernel_memory;
    conexion_kernel_memory = iniciar_conexion(config_kernel_scheduler.ip_kernel_memory,config_kernel_scheduler.puerto_kernel_memory,logger);

    //IO
    int conexion_io;
    conexion_io = iniciar_conexion(config_kernel_scheduler.ip_io,config_kernel_scheduler.puerto_io,logger);

    //CPU
    int conexion_cpu;
    conexion_cpu = iniciar_conexion(config_kernel_scheduler.ip_cpu,config_kernel_scheduler.puerto_cpu,logger);

    //Finalizar Conexiones

    //Kernel Memory
    terminar_programa(conexion_kernel_memory,logger,config);
    liberar_conexion(conexion_kernel_memory);

    //IO
    terminar_programa(conexion_io,logger,config);
    liberar_conexion(conexion_io);

    //CPU
    terminar_programa(conexion_cpu,logger,config);
    liberar_conexion(conexion_cpu);


    return 0;
}

t_config_kernel_scheduler cargar_configuracion (t_config* config){
    t_config_kernel_scheduler config_kernel_scheduler;

    config_kernel_scheduler.ip_kernel_memory = config_get_string_value(config,"IP_KERNEL_MEMORY");
    config_kernel_scheduler.puerto_kernel_memory = config_get_string_value(config,"PUERTO_KERNEL_MEMORY");
    config_kernel_scheduler.ip_io = config_get_string_value(config,"IP_IO");
    config_kernel_scheduler.puerto_io = config_get_string_value(config,"PUERTO_IO");
    config_kernel_scheduler.ip_cpu = config_get_string_value(config,"IP_CPU");
    config_kernel_scheduler.puerto_cpu = config_get_string_value(config,"PUERTO_CPU");
    config_kernel_scheduler.log_level = config_get_string_value(config,"LOG_LEVEL");

    return config_kernel_scheduler;
}
