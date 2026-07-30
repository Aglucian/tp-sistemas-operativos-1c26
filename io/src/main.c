#include "main.h"
#include <utils/hello.h>

t_config *aConfig;
t_log *logger;

int kernel_scheduler_fd;

int main(int argc, char* argv[]) {
    // validar argc
    // leer config
    // parsear tipo
    // crear logger
    // conectarse al kernel scheduler
    // handshake
    // loop de atencion

        logger = log_create("tp_requiemSO.log", "log_IO", 1, LOG_LEVEL_INFO); 
        if(logger){
            log_info(logger, "Se ha creado el log exitosamente");
        }else{
            return -1;
        }

        archivo_Config = config_create("IO.config");
        if(archivo_Config){
            log_info(logger, "Archivo creado correctamente");
        }else{
            return -1;
        }
    
        kernel_scheduler_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_SCHEDULER"));
        if (kernel_scheduler_fd){
            log_info(logger, "El servidor esta escuchando kernel scheduler");
        }
        int kernel_scheduler_conexion_fd = escucharPuerto(kernel_scheduler_fd);
        
        if (kernel_scheduler_conexion_fd){
            log_info(logger, "El servidor se conecto con kernel scheduler");
        }


    return 0;
}
