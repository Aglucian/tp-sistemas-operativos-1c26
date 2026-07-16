#include "main.h"
#include <utils/hello.h>

int main(int argc, char* argv[]) {
    //variables
    t_log* logger;
    t_config* config;
    t_config_swap config_swap;

    //Inicializacion
    logger = iniciar_logger("cpu.log","cpu");
    config = iniciar_config("cpu.config");
    log_info(logger,"Config creada con exito");
    log_info(logger,"Config cargada con exito");

    config_swap = cargar_configuracion(config);
    log_info(logger,"Conexion creada");
    
    log_info(logger, "Intentando conectar en puerto %s...", config_swap.puerto_kernel_memory);   
    int conexion=-1;
    // Llamamos a tu función iniciar_conexion de utils/socket.h
    conexion = iniciar_conexion(config_swap.ip_kernel_memory,config_swap.puerto_kernel_memory, logger);
    // Asumiendo que iniciar_conexion devuelve -1 si falla (revisa la implementación en tu utils/socket.c)
    if (conexion != -1) {
        log_info(logger, "¡Conexion exitosa en el puerto %s!", config_swap.puerto_kernel_memory);
        saludar("swap");
        handshake_cliente(conexion, logger);
	    liberar_conexion(conexion);
        return 0; // Devolvemos el socket válido
    }else{
    log_warning(logger, "Fallo conexion en puerto %s.", config_swap.puerto_kernel_memory);
    return -1; // Retornamos -1 si probó el puerto y no funcionó
    }
}

/*----------Configuracion para CPU----------*/
t_config_swap cargar_configuracion (t_config* config){
    t_config_swap config_swap;

    config_swap.ip_kernel_memory = config_get_string_value(config,"IP_KERNEL_MEMORY");
    config_swap.puerto_kernel_memory = config_get_string_value(config,"PUERTO_KERNEL_MEMORY");
    config_swap.log_level = config_get_string_value(config,"LOG_LEVEL");
    config_swap.swap_file_path = config_get_string_value(config,"SWAP_FILE");
    config_swap.swap_file_size = config_get_string_value(config,"SWAP_FILE_SIZE");
    config_swap.block_size = config_get_string_value(config,"BLOCK_SIZE");
    return config_swap;
}
/*----------Configuracion para CPU----------*/