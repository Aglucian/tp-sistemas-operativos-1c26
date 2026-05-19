#include "main.h"

int main(int argc, char* argv[]) {

    saludar("kernel_scheduler");

    // Logs
    t_log* logger;
    logger = iniciar_logger("kernel_scheduler.log","kernel_scheduler");

    //config
    t_config* config;
    t_config_kernel_scheduler config_kernel_scheduler;
    config = iniciar_config("cpu.config");
    config_kernel_scheduler = cargar_configuracion(config);
    pthread_t hilos_cpu;

    // Conexiones

    esperarCpu(config_kernel_scheduler.puerto_cpu, config_kernel_scheduler.puerto_cpu, "CPU", logger, &hilos_cpu);

    //Kernel Memory
    // int conexion_kernel_memory;
    // conexion_kernel_memory = iniciar_conexion(config_kernel_scheduler.ip_kernel_memory,config_kernel_scheduler.puerto_kernel_memory,logger);

    

    //Finalizar Conexiones

    // //Kernel Memory
    // terminar_programa(conexion_kernel_memory,logger,config);
    // liberar_conexion(conexion_kernel_memory);

    // //IO
    // terminar_programa(conexion_io,logger,config);
    // liberar_conexion(conexion_io);

    // //CPU
    // terminar_programa(conexion_cpu,logger,config);
    // liberar_conexion(conexion_cpu);


    return 0;
}

void *esperarCpu(char* puerto_inicial, char* puerto, char* tipo_conexion, t_log* logger, pthread_t* hilo_cpu){
    pthread_t hilo_hijo_cpu;
    if (atoi(puerto_inicial) <= atoi(puerto) && atoi(puerto) <= atoi(aumentarPuertoEnValor(puerto, 10))){
        int pid = fork();
        if(pid == 0){
            pthread_create(hilo_cpu, NULL,esperarCpu(puerto_inicial, aumentarPuertoEnValor(puerto, 1),"CPU", logger, &hilo_hijo_cpu), NULL);
            pthread_join(hilo_cpu, NULL);
        } else if (pid >0) {
            while(true){
                pthread_t hilo_servidor_cpu;
                iniciar_servidor(puerto, tipo_conexion, logger, &hilo_servidor_cpu);
                break;
            }
            waitpid(pid, NULL, 0);
        } else {
            perror("forkeando");
        }
    }
}

char* aumentarPuertoEnValor (char* puerto, int valor){
    int contenido = atoi(puerto);
    
    // 2. Sumarle 1
    contenido = contenido + valor;
    

    sprintf(puerto, "%d", contenido);
    
    return puerto;
}

t_config_kernel_scheduler cargar_configuracion (t_config* config){
    t_config_kernel_scheduler config_kernel_scheduler;

    config_kernel_scheduler.ip_kernel_memory = config_get_string_value(config,"IP_KERNEL_MEMORY");
    config_kernel_scheduler.puerto_kernel_memory = config_get_string_value(config,"PUERTO_KERNEL_MEMORY");
    config_kernel_scheduler.ip_io = config_get_string_value(config,"IP_IO");
    config_kernel_scheduler.puerto_io = config_get_string_value(config,"PUERTO_IO");
    config_kernel_scheduler.ip_cpu = config_get_string_value(config,"IP_CPU");
    config_kernel_scheduler.puerto_cpu = config_get_string_value(config,"PUERTO_CPU");
    config_kernel_scheduler.log_level = config_get_string_value(config,"LOG_LEVEL");

    return config_kernel_scheduler;
}
