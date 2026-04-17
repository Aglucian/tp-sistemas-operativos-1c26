#include <main.h>

int main(int argc, char* argv[]) {
    
saludar("memory_stick");

// valido parametros
// ./bin/memory_stick [Archivo Config] [Tamaño]
if (argc < 3) {
    fprintf(stderr, "Faltan parámetros. Uso: %s [Config] [Tamaño]\n", argv[0]);
    return EXIT_FAILURE;
}

t_log* logger;
t_config* config;
t_config_memory_stick config_memory_stick;
    
void* memoria_principal;
char* ruta_config = argv[1];
int tamano_memoria = atoi(argv[2]);

int conexion_kernel_memory;

// log
logger = iniciar_logger("memory_stick.log", "MEMORY_STICK");

//config
config = iniciar_config(ruta_config);
log_info(logger,"Config creada con exito");
config_memory_stick = cargar_configuracion(config);
log_info(logger,"Config cargada con exito");

// reservo con malloc() la cantidad de memoria
memoria_principal = malloc(tamano_memoria);
validar_recurso(memoria_principal, "Memoria Principal", "malloc");
memset(memoria_principal, 0, tamano_memoria); // limpiar basura
log_info(logger, "Memoria de %d bytes reservada", tamano_memoria);

// conexion con KERNEL MEMORY -- rol ciente
conexion_kernel_memory = crear_conexion(config_memory_stick.ip_kernel_memory, config_memory_stick.puerto_kernel_memory);
handshake_cliente(conexion_kernel_memory, logger);
log_info(logger, "Conexión creada con Kernel Memory");
    if (conexion_kernel_memory == -1) {
        log_error(logger, "No se pudo conectar a Kernel Memory");
        exit(EXIT_FAILURE);
    }

// escuchar conexiones de CPUs -- rol servidor
char* puerto_escucha = config_memory_stick.puerto_escucha;
int socket_servidor = crear_servidor(puerto_escucha, logger);
log_info(logger, "Memory Stick listo para recibir CPUs en puerto %s", puerto_escucha);

while (1) {
    int* socket_cpu = malloc(sizeof(int));
    *socket_cpu = accept(socket_servidor, NULL, NULL);
      
    if (*socket_cpu != -1) {
        log_info(logger, "Nueva CPU conectada");
        
        int id_cpu = 0; //todavia no recibimos el id
        handshake_server(*socket_cpu, logger); 
        
        if(id_cpu != -1){
        // argumentos para el hilo
        t_hilo_cpu_args* args = malloc(sizeof(t_hilo_cpu_args));
        args->socket_cliente = *socket_cpu;
        args->logger = logger;
        args->memoria_principal = memoria_principal;
        args->id_cpu = id_cpu;

        pthread_t thread;
        pthread_create(&thread, NULL, (void*) atender_cliente_cpu, (void*)args);
        pthread_detach(thread);
        free(socket_cpu);
        } else {
            log_error(logger,"Fallo el handshake con CPU");
            free(socket_cpu);
        }
    }
    }

    // aca se llega con una señal de interrupción
    free(memoria_principal);
    terminar_programa(conexion_kernel_memory, logger, config);
    log_info(logger,"Conexion terminada con Kernel Memory");
    return 0;


}

t_config_memory_stick cargar_configuracion (t_config* config){
    t_config_memory_stick config_memory_stick;

    config_memory_stick.ip_kernel_memory = config_get_string_value(config,"IP_KERNEL_MEMORY");
    config_memory_stick.puerto_kernel_memory = config_get_string_value(config,"PUERTO_KERNEL_MEMORY");
    config_memory_stick.puerto_escucha = config_get_string_value(config, "PUERTO");
    config_memory_stick.memory_delay =  config_get_int_value(config, "MEMORY_DELAY");
    config_memory_stick.log_level = config_get_string_value(config,"LOG_LEVEL");
    
    return config_memory_stick;
}

void atender_cliente_cpu(t_hilo_cpu_args* args) {
    int socket = args->socket_cliente;
    int id = args->id_cpu;
    t_log* logger = args->logger;

    log_info(logger, "Atendiendo CPU #%d", id);

    while (1) {
        int cod_op = recibir_operacion(socket);

        if (cod_op == -1) {
            log_error(logger, "La CPU #%d se ha desconectado.", id);
            break; 
        }

        // por ahora, cualquier operacion que mande la CPU no tiene efecto 
        log_info(logger, "Se recibió una petición de la CPU #%d", id);
        
    }

    close(socket);
    free(args);
    log_info(logger, "Finalizando hilo de atención para CPU #%d", id);
}