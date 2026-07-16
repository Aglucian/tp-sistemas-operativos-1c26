#ifndef CPU_H_
#define CPU_H_

#include <utils/herramientas.h>
#include <utils/socket.h>

typedef struct 
{
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* log_level;
}t_config_cpu;

t_config_cpu cargar_configuracion(t_config*);


#endif /* CPU_H_ */