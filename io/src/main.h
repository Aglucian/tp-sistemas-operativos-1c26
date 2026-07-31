#ifndef IO_H_
#define IO_H_

#include <utils/comunicacion_utils.h>
#include <commons/config.h>
#include <commons/log.h>

typedef struct {
    char* ip_kernel_scheduler;
    char* puerto_kernel_scheduler;
    char* log_level;
} t_config_io;

#endif
