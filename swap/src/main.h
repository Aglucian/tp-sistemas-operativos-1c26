#ifndef SWAP_H_
#define SWAP_H_

#include <utils/herramientas.h>
#include <utils/socket.h>
#include <utils/hello.h>
#include <commons/log.h>
#include <commons/config.h>

typedef struct 
{
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* log_level;
    char* swap_file_path;
    char* swap_file_size;
    char* block_size;
}t_config_swap;

t_config_swap cargar_configuracion(t_config*);


#endif /* MAIN_H_ */