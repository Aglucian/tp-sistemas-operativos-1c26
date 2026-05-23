#include "main.h"

int main(int argc, char* argv[]) {
    //variables
    int instancia = argc;
    // int conexion_k_memory;
    t_log* logger;
    t_config* config;
    t_config_cpu config_cpu;

    //Inicializacion
    logger = iniciar_logger("cpu.log","cpu");
    config = iniciar_config("cpu.config");
    log_info(logger,"Config creada con exito");
    log_info(logger,"Config cargada con exito");

    config_cpu = cargar_configuracion(config);
    log_info(logger,"Conexion creada");
    
    // Empaquetamos los argumentos para pasárselos a los hilos
    t_args_hilo* args = malloc(sizeof(t_args_hilo));
    args->config = &config_cpu;
    args->logger = logger;

    // 2. Declaramos los identificadores de los hilos
    pthread_t hilo_kernel_memory; 
    pthread_t hilo_kernel_scheduler; 
    pthread_t hilo_memory_stick;

    log_info(logger, "Iniciando hilos de conexión...");

    // 3. Creamos los hilos (arrancan a ejecutarse en paralelo de inmediato)
    pthread_create(&hilo_memory_stick, NULL, rutina_memory_stick, (void*)args);
    pthread_create(&hilo_kernel_scheduler, NULL, rutina_kernel_scheduler, (void*)args);
    pthread_create(&hilo_kernel_memory, NULL, rutina_kernel_memory, (void*)args);


    //saludo
    saludar("cpu");
    
    // 4. Esperamos a que los hilos terminen (espero :) )
    // pthread_join bloquea el main() para que el programa no se cierre instantáneamente.
    pthread_join(hilo_memory_stick, NULL);
    pthread_join(hilo_kernel_memory, NULL);
    pthread_join(hilo_kernel_scheduler, NULL);

    log_info(logger, "Hilos finalizados. Cerrando programa.");

    free(args);
    config_destroy(config);
    log_destroy(logger);
    
    return 0;
}

/*-------------Rutinas de conexion por modulo-------------*/
void* rutina_kernel_memory(void*arg){
    //Desempaquetado de argumentos
    t_args_hilo* args= (t_args_hilo*)arg;
    log_info(args->logger,"[HILO KERNEL MEMORY] Intentando conexion ...");
    int conexion_k_memory = conectar_rango_puertos(
        args->config->ip_kernel_memory, 
        args->config->puerto_kernel_memory, 
        args->config->puerto_fin_kernel_memory, 
        args->logger);

    //Check de validez de la conexion    
    if (conexion_k_memory != -1) {
        // Lógica de recibir/enviar cosas a memoria en un bucle while(1)
        // ...
        liberar_conexion(conexion_k_memory);
    }

    return NULL; // El hilo termina al retornar
}
void* rutina_kernel_scheduler(void*arg){
    //Desempaquetado de argumentos
    t_args_hilo* args= (t_args_hilo*)arg;
    log_info(args->logger,"[HILO KERNEL SCHEDULER] Intentando conexion ...");
    int conexion_k_scheduler = conectar_rango_puertos(
        args->config->ip_kernel_scheduler, 
        args->config->puerto_kernel_scheduler, 
        args->config->puerto_fin_kernel_scheduler, 
        args->logger);

    //Check de validez de la conexion    
    if (conexion_k_scheduler != -1) {
        // Lógica de recibir/enviar cosas a memoria en un bucle while(1)
        // ...
        liberar_conexion(conexion_k_scheduler);
    }

    return NULL; // El hilo termina al retornar
}
void* rutina_memory_stick(void*arg){
    //Desempaquetado de argumentos
    t_args_hilo* args= (t_args_hilo*)arg;
    log_info(args->logger,"[HILO MEMORY STICK] Intentando conexion ...");
    int conexion_memory_stick = conectar_rango_puertos(
        args->config->ip_memory_stick, 
        args->config->puerto_memory_stick, 
        args->config->puerto_fin_memory_stick, 
        args->logger);

    //Check de validez de la conexion    
    if (conexion_memory_stick != -1) {
        // Lógica de recibir/enviar cosas a memoria en un bucle while(1)
        // ...
        liberar_conexion(conexion_memory_stick);
    }

    return NULL; // El hilo termina al retornar
}
/*-------------Rutinas de conexion por modulo-------------*/





/*----------Configuracion para CPU----------*/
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
/*----------Configuracion para CPU----------*/
