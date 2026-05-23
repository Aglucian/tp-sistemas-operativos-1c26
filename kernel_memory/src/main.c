#include "main.h"

int cpu_fd;
int kernel_scheduler_conexion_fd;
int swap_conexion_fd;

t_config* aConfig;
t_log* logger;

// Prototipos de funciones de hilos
void* hilo_kernel_scheduler(void* arg);
void* hilo_swap(void* arg);
void* servidor_memory_stick(void* arg);
void* servidor_cpu(void* arg);

// Prototipos para manejar a cada cliente de multiples conexiones
void* atender_cliente_memory_stick(void* arg);
void* atender_cliente_cpu(void* arg);

int main(int argc, char* argv[]) {
    logger = crearLogger("tp_requiemSO.log", "log_kernel_memory", LOG_LEVEL_INFO);
    aConfig = crearArchivoConfig("kernel_memory.config");

    // Declaracion de hilos
    pthread_t thread_scheduler, thread_swap, thread_ms, thread_cpu;

    // Los hilos para conexiones únicas (Kernel_Scheduler, Swap)
    pthread_create(&thread_scheduler, NULL, hilo_kernel_scheduler, NULL);
    pthread_create(&thread_swap, NULL, hilo_swap, NULL);

    // Los hilos servidores para conexiones múltiples (CPU, Memory Stick)
    pthread_create(&thread_ms, NULL, servidor_memory_stick, NULL);
    pthread_create(&thread_cpu, NULL, servidor_cpu, NULL);


    pthread_join(thread_scheduler, NULL);
    pthread_join(thread_swap, NULL);
    pthread_join(thread_ms, NULL);
    pthread_join(thread_cpu, NULL);

    config_destroy(aConfig);
    log_destroy(logger);
        
    return 0;
}

t_log* crearLogger(char* archivoLog, char* nombreLog, t_log_level level){
    return log_create(archivoLog, nombreLog, 1, level); 
}

t_config* crearArchivoConfig(char* rutaConfig){
    t_config* archivoConfiguracion = config_create(rutaConfig);
    if(archivoConfiguracion){
        log_info(logger, "Se ha creado el archivo de configuracion exitosamente");
    }else{
        log_error(logger, "No se pudo crear el archivo de configuracion");
    }
    return archivoConfiguracion;
}

// =========================================================
// MÓDULOS DE CONEXIÓN ÚNICA
// =========================================================

void* hilo_kernel_scheduler(void* arg){
    int kernel_scheduler_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_SCHEDULER"));
    if (kernel_scheduler_fd) log_info(logger, "Escuchando Kernel Scheduler");
    
    kernel_scheduler_conexion_fd = escucharPuerto(kernel_scheduler_fd);
    if (kernel_scheduler_conexion_fd){
        log_info(logger, "Conectado con Kernel Scheduler");
        // Falta implementar while(1) para manejos de paquetes
    }else{
        log_error(logger, "ERROR no se pudo conectar con kernel scheduler");
    }
    return NULL;
}

void* hilo_swap(void* arg){
    int swap_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_SWAP"));
    if (swap_fd) log_info(logger, "Escuchando Swap");
    
    swap_conexion_fd = escucharPuerto(swap_fd);
    if (swap_conexion_fd){
        log_info(logger, "Conectado con Swap");
        // Falta implementar while(1) para manejos de paquetes
    }
    return NULL;
}

// =========================================================
// MÓDULOS DE CONEXIONES MÚLTIPLES
// =========================================================

void* servidor_memory_stick(void* arg){
    int kernel_memory_stick_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_MEMORY_STICK"));
    if (kernel_memory_stick_fd) log_info(logger, "Escuchando múltiples Memory Stick's");
    
    while(1) {

        int* socket_cliente = malloc(sizeof(int));
        *socket_cliente = escucharPuerto(kernel_memory_stick_fd);
        
        if (*socket_cliente){
            log_info(logger, "Nuevo Memory Stick conectado");
            pthread_t hilo_cliente;
            pthread_create(&hilo_cliente, NULL, atender_cliente_memory_stick, (void*) socket_cliente);
            pthread_detach(hilo_cliente);
        } else {
            log_error(logger, "ERROR, fallo al conectar un Memory Stick");
            free(socket_cliente);
        }
    }
    return NULL;
}

void* servidor_cpu(void* arg){
    cpu_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_CPU"));
    if (cpu_fd) log_info(logger, "Escuchando múltiples CPU's");
    
    while(1) {
        int* socket_cliente = malloc(sizeof(int));
        *socket_cliente = escucharPuerto(cpu_fd);
        
        if (*socket_cliente){
            log_info(logger, "Nueva CPU conectada");
            pthread_t hilo_cliente;
            pthread_create(&hilo_cliente, NULL, atender_cliente_cpu, (void*) socket_cliente);
            pthread_detach(hilo_cliente);
        } else {
            log_error(logger, "ERROR, fallo al conectar una CPU");
            free(socket_cliente);
        }
    }
    return NULL;
}