#include "main.h"

//Lee los campos de t_config_swap desde el archivo de configuracion. Los numericos usan config_get_int_value.
t_config_swap cargar_configuracion(t_config* config)
{
    t_config_swap config_swap;

    config_swap.ip_kernel_memory  = config_get_string_value(config, "IP_KERNEL_MEMORY");
    config_swap.puerto_kernel_memory = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");
    config_swap.log_level         = config_get_string_value(config, "LOG_LEVEL");
    config_swap.swap_file_path    = config_get_string_value(config, "SWAP_FILE_PATH");
    config_swap.swap_file_size    = config_get_int_value(config, "SWAP_FILE_SIZE");
    config_swap.block_size        = config_get_int_value(config, "BLOCK_SIZE");

    return config_swap;
}
