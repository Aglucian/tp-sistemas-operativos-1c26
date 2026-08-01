#include "utils.h"

/*---------------Conexion multi-puerto---------------*/
void* conexion(char* ip, char* puerto,char*puerto_fin, t_log* logger, char* modulo){
    int conexion,caso;
    if (strcmp(modulo,"KERNEL_MEMORY") == 0){
        log_info(logger, "Conectando con KERNEL_MEMORY");
        caso = 1;
    } else if (strcmp(modulo,"KERNEL_SCHEDULER") == 0){
        log_info(logger, "Conectando con KERNEL_SCHEDULER");
        caso = 2;
    } else if (strcmp(modulo,"MEMORY_STICK") == 0){
        log_info(logger, "Conectando con MEMORY_STICK");
        caso = 3;
    }
    bool activa = true;

    char puerto_siguiente[10];
    //snprintf(puerto_siguiente, sizeof(puerto_siguiente), "%d", PUERTO_GLOBAL);
    // conexion = iniciar_conexion(ip,puerto_siguiente,logger);
    // while (conexion==-1 && PUERTO_GLOBAL<puerto_fin)
    // {
    //     PUERTO_GLOBAL++;
    //     char puerto_siguiente[10];
    //     snprintf(puerto_siguiente, sizeof(puerto_siguiente), "%d", PUERTO_GLOBAL);
    //     conexion = iniciar_conexion_multipuerto(ip,puerto_siguiente,puerto_fin,logger);
        
    // }

int iniciar_conexion_multipuerto(char* ip, char* puerto,char* puerto_fin, t_log* logger) {

        int socket = crear_conexion(ip, puerto,logger);
        if(socket == -1){
            log_warning(logger,"No se pudo establecer la conexión. Abortando handshake.");
            
            return;
        }
        log_info(logger,"Conexion creada puerto:%s, ip:%s",puerto,ip);
        handshake_cliente(socket, logger);
        liberar_conexion(socket);

    	return socket;
}
    
    
    while(activa){
        switch(caso){
            case 1:
                while(1){sleep(10);}
                // Kernel Memory
                //Hacer algo
                break;
            case 2:
                // Kernel Scheduler
                // Hacer algo
                break;
            case 3:
                // Memory Stick
                // Hacer algo
                break;
        }
        // Hacer algo
        activa = false;
    }
    liberar_conexion(conexion);
    return NULL;
}

int conectar_rango_puertos(char* ip, char* puerto_base_str, char* puerto_fin_str, t_log* logger) {
    // Convertimos los strings a enteros para poder armar el bucle for
    int puerto_base = atoi(puerto_base_str);
    int puerto_fin = atoi(puerto_fin_str);
    
    char puerto_actual_str[10];
    int conexion = -1;

    for (int p = puerto_base; p <= puerto_fin; p++) {
        // Convertimos el número actual de nuevo a char*
        snprintf(puerto_actual_str, sizeof(puerto_actual_str), "%d", p);
        
        log_info(logger, "Intentando conectar en puerto %s...", puerto_actual_str);
        
        // Llamamos a tu función iniciar_conexion de utils/socket.h
        conexion = iniciar_conexion(ip, puerto_actual_str, logger);
        
        // Asumiendo que iniciar_conexion devuelve -1 si falla (revisa la implementación en tu utils/socket.c)
        if (conexion != -1) {
            log_info(logger, "¡Conexion exitosa en el puerto %s!", puerto_actual_str);
            return conexion; // Devolvemos el socket válido
        }
        
        log_warning(logger, "Fallo conexion en puerto %s. Probando el siguiente...", puerto_actual_str);
    }

    return -1; // Retornamos -1 si probó todos los puertos y ninguno funcionó
}

/*---------------Conexion multi-puerto---------------*/