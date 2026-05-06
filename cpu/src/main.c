#include "main.h"
#include <utils/hello.h>
int global = 0;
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
    	pthread_create(&hilo_kernel_memory,NULL,conexion(config_cpu.ip_kernel_memory, config_cpu.puerto_kernel_memory, logger,"KERNEL_MEMORY"),NULL);
    	pthread_join(hilo_kernel_memory,NULL);
        pthread_create(&hilo_kernel_scheduler,NULL,conexion(config_cpu.ip_kernel_scheduler, config_cpu.puerto_kernel_scheduler, logger,"KERNEL_SCHEDULER"),NULL);
    	pthread_join(hilo_kernel_scheduler,NULL);
        pthread_create(&hilo_memory_stick,NULL,conexion(config_cpu.ip_memory_stick, config_cpu.puerto_memory_stick, logger,"MEMORY_STICK"),NULL);
    	pthread_join(hilo_memory_stick,NULL); 
    } else if (pid >0) {
    	printData();
        waitpid(pid, NULL, 0);
    } else {
    	perror("forkeando");
    }
    
    //logs
    //config
    //conexion kernel memory
    //conexion_k_memory = iniciar_conexion(config_cpu.ip_kernel_memory,config_cpu.puerto_kernel_memory,logger);
    // terminar_programa(conexion_k_memory,logger,config);
    log_info(logger,"Conexion Terminada");
    //liberar_conexion(conexion_k_memory);
    log_info(logger,"Conexion liberada");
    
    return 0;
}

void* conexion(char* ip, char* puerto, t_log* logger, char* modulo){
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
    conexion = iniciar_conexion(ip,puerto,logger);
    while(activa){
        switch(caso){
            case 1:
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
    config_cpu.ip_kernel_scheduler = config_get_string_value(config,"KERNEL_SCHEDULER_IP");
    config_cpu.puerto_kernel_scheduler = config_get_string_value(config,"KERNEL_SCHEDULER_PUERTO");
    config_cpu.ip_kernel_scheduler = config_get_string_value(config,"MEMORY_STICK_IP");
    config_cpu.puerto_kernel_scheduler = config_get_string_value(config,"MEMORY_STICK_PUERTO");
    config_cpu.log_level = config_get_string_value(config,"LOG_LEVEL");
    return config_cpu;
}

void* printDataAndWait(){

	printData();

	sleep(100);

	return EXIT_SUCCESS;
}

void* printData(){

	pid_t pid, ppid, tid;

	pid = getpid();
	ppid = getppid();
	tid = syscall(SYS_gettid);
	global++;

	printf("PPID: %d\nPID: %d\nTID: %d\nGlobal: %d\n\n", ppid, pid, tid, global);

	return EXIT_SUCCESS;
}