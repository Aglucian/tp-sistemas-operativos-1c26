#include "main.h"
#include <utils/hello.h>

int main(int argc, char* argv[]) {\

    int conexion_k_memory;
    t_log* logger;
    t_config* config;
    t_config_cpu config_cpu;

    saludar("cpu");

    //logs
    logger = iniciar_logger("cpu.log","cpu");
    //config
    config = iniciar_config("cpu.config");
    config_cpu = cargar_configuracion(config);

    //conexion kernel memory
    conexion_k_memory = iniciar_conexion(config_cpu.ip_kernel_memory,config_cpu.puerto_kernel_memory,logger);
    terminar_programa(conexion_k_memory,logger,config);
    liberar_conexion(conexion_k_memory);
    
    return 0;
}

t_config_cpu cargar_configuracion (t_config* config){
    t_config_cpu config_cpu;

    config_cpu.ip_kernel_memory = config_get_string_value(config,"IP");
    config_cpu.puerto_kernel_memory = config_get_string_value(config,"PUERTO");
    config_cpu.log_level = config_get_string_value(config,"LOG_LEVEL");
}