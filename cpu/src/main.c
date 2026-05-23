#include "main.h"
#include <utils/hello.h>
int PUERTO_GLOBAL= 8000;

int main(int argc, char* argv[]) {\
    //variables
    int instancia = argc;
    // int conexion_k_memory;
    t_log* logger;
    t_config* config;
    t_config_cpu config_cpu;
    pthread_t hilo_kernel_memory, hilo_kernel_scheduler, hilo_memory_stick;
    logger = iniciar_logger("cpu.log","cpu");
    config = iniciar_config("cpu.config");
    log_info(logger,"Config creada con exito");
    log_info(logger,"Config cargada con exito");
    config_cpu = cargar_configuracion(config);
    log_info(logger,"Conexion creada");
    
    //saludo
    saludar("cpu");
    
    int pid = fork();
    if(pid == 0){ //hijo
        //luego implementar para varios
        //Conexion Kernel Memory
        char puerto[10];
        snprintf(puerto, sizeof(puerto), "%d", PUERTO_GLOBAL);
        printf("Puerto %s",puerto);
    	pthread_create(&hilo_kernel_memory,NULL,conexion(config_cpu.ip_kernel_memory,config_cpu.puerto_kernel_memory ,config_cpu.puerto_fin_kernel_memory, logger,"KERNEL_MEMORY"),NULL);
    	pthread_join(hilo_kernel_memory,NULL);
        //Conexion Kernel Scheduler
        pthread_create(&hilo_kernel_scheduler,NULL,conexion(config_cpu.ip_kernel_scheduler, config_cpu.puerto_kernel_scheduler,config_cpu.puerto_fin_kernel_scheduler, logger,"KERNEL_SCHEDULER"),NULL);
    	pthread_join(hilo_kernel_scheduler,NULL);
        //Conexion Memory Stick
        pthread_create(&hilo_memory_stick,NULL,conexion(config_cpu.ip_memory_stick, config_cpu.puerto_memory_stick,config_cpu.puerto_fin_memory_stick, logger,"MEMORY_STICK"),NULL);
    	pthread_join(hilo_memory_stick,NULL); 
    } else if (pid >0) {
    	//printData();
        waitpid(pid, NULL, 0);
    } else {
    	perror("forkeando");
    }
    
    //logs
    log_info(logger,"Conexion Terminada");
    //liberar_conexion(conexion_k_memory);
    log_info(logger,"Conexion liberada");
    
    return 0;
}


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
    snprintf(puerto_siguiente, sizeof(puerto_siguiente), "%d", PUERTO_GLOBAL);
    conexion = iniciar_conexion(ip,puerto_siguiente,logger);
    while (conexion==-1 && PUERTO_GLOBAL<8100)
    {
        PUERTO_GLOBAL++;
        char puerto_siguiente[10];
        snprintf(puerto_siguiente, sizeof(puerto_siguiente), "%d", PUERTO_GLOBAL);
        conexion = iniciar_conexion_cpu(ip,puerto_siguiente,puerto_fin,logger);
        
    }

int iniciar_conexion_cpu(char* ip, char* puerto,char* puerto_fin, t_log* logger) {
    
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

t_config_cpu cargar_configuracion (t_config* config){
    t_config_cpu config_cpu;

    config_cpu.ip_kernel_memory = config_get_string_value(config,"KERNEL_MEMORY_IP");
    config_cpu.puerto_kernel_memory = config_get_string_value(config,"KERNEL_MEMORY_PUERTO");
    config_cpu.puerto_fin_kernel_memory = config_get_string_value(config,"KERNEL_MEMORY_PUERTO_FIN");
    config_cpu.ip_kernel_scheduler = config_get_string_value(config,"KERNEL_SCHEDULER_IP");
    config_cpu.puerto_kernel_scheduler = config_get_string_value(config,"KERNEL_SCHEDULER_PUERTO");
    config_cpu.puerto_fin_kernel_memory = config_get_string_value(config,"KERNEL_MEMORY_PUERTO_FIN");
    config_cpu.ip_kernel_scheduler = config_get_string_value(config,"MEMORY_STICK_IP");
    config_cpu.puerto_kernel_scheduler = config_get_string_value(config,"MEMORY_STICK_PUERTO");
    config_cpu.puerto_fin_kernel_memory = config_get_string_value(config,"KERNEL_MEMORY_PUERTO_FIN");
    config_cpu.log_level = config_get_string_value(config,"LOG_LEVEL");
    return config_cpu;
}
