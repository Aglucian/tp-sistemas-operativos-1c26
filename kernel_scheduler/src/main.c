#include "main.h"

int main(int argc, char* argv[]) {

    saludar("kernel_scheduler");

    // Logs
    t_log* logger;
    logger = iniciar_logger("kernel_scheduler.log","kernel_scheduler");
    

    //config
    t_config* config;
    t_config_kernel_scheduler config_kernel_scheduler;
    config = iniciar_config("kernel_scheduler.config");
    config_kernel_scheduler = cargar_configuracion(config);

    int puerto_inicial = config_get_int_value(config, "PUERTO_CPU"); 

    // UN SOLO FORK para proteger al Main
    int pid_admin_cpu = fork();

    if (pid_admin_cpu == 0) {
        log_info(logger, "Hola 1");
        // Reservamos memoria para los argumentos iniciales
        t_args_cambio_puerto* args_iniciales = malloc(sizeof(t_args_cambio_puerto));
        args_iniciales->puerto_actual = puerto_inicial;
        args_iniciales->tipo_conexion = "CPU";
        args_iniciales->logger = logger;

        // Arrancamos la cadena en el puerto inicial
        esperar_multiples_cpus(args_iniciales);
        
        exit(0); 
    }

    while(1){
        sleep(1);
    }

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

void* esperar_multiples_cpus(void* args_void) {
    t_args_cambio_puerto* args = (t_args_cambio_puerto*) args_void;
    t_log* logger = args->logger;

    log_info(logger, "Entro a la funcion");

    // Convertimos el puerto actual a string con memoria segura
    char str_puerto[100];
    sprintf(str_puerto, "%d", args->puerto_actual);

    log_info(logger, "Abriendo escucha de %s en el puerto %s...", args->tipo_conexion, str_puerto);
    
    // 1. Creamos el servidor en el puerto actual
    int socket_servidor = crear_servidor(str_puerto, logger);

    // 2. Nos quedamos bloqueados esperando que se conecte la CPU de ESTE puerto
    int *socket_cliente = malloc(sizeof(int));
    *socket_cliente = accept(socket_servidor, NULL, NULL);
    
    log_info(logger, "¡Se conectó una CPU en el puerto %s!", str_puerto);
    handshake_server(*socket_cliente, logger);

    // 3. ¡EL TRUCO!: Como ya se conectó alguien aquí, disparamos el siguiente puerto
    // Creamos los argumentos para el puerto + 1 (ej: 8001)
    t_args_cambio_puerto* args_siguiente = malloc(sizeof(t_args_cambio_puerto));
    args_siguiente->puerto_actual = args->puerto_actual + 1;
    args_siguiente->tipo_conexion = args->tipo_conexion;
    args_siguiente->logger = logger;

    pthread_t hilo_siguiente_puerto;
    // PASAMOS LA FUNCIÓN (sin ejecutarla con paréntesis) para que el nuevo hilo abra el puerto siguiente
    pthread_create(&hilo_siguiente_puerto, NULL, esperar_multiples_cpus, (void*)args_siguiente);
    pthread_detach(hilo_siguiente_puerto);

    // 4. Este hilo actual se transforma en el encargado de atender a la CPU que se acaba de conectar
    parametros_atender* args_atender = malloc(sizeof(parametros_atender));
    args_atender->socket_cliente = socket_cliente;
    args_atender->logger = logger;

    // Ejecutamos tu función de atención de forma directa en este hilo
    atender_cliente((void*)args_atender);

    // Al terminar (desconexión), cerramos el socket de escucha de este puerto y liberamos memoria
    close(socket_servidor);
    free(args);
    return NULL;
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
