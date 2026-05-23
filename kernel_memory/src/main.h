#ifndef KERNER_MEMORY_MAIN_H_
#define KERNER_MEMORY_MAIN_H_

#include <utils/utilidades.h>

t_config* crearArchivoConfig(char* rutaConfig);
t_log* crearLogger(char* archivoLog, char* nombreLog, t_log_level level);
void* conectarseConKerner_Scheduler();
void* conectarseConSwap();



#endif