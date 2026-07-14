#include <utils/socket.h>
#include "main.h"


int cpu_fd;

t_list* memory_sticks;
t_list* huecos_libres;
t_list* procesos;

uint32_t tamanio_memoria_total;

pthread_mutex_t mutex_memory_sticks;
pthread_mutex_t mutex_huecos;
pthread_mutex_t mutex_procesos;


int main(int argc, char* argv[]) {
        logger = iniciar_logger("tp_requiemSO.log", "log_kernel_memory");
        if (logger == NULL) return EXIT_FAILURE;

        aConfig = iniciar_config("kernel_memory.config");
        if(aConfig == NULL){
            log_destroy(logger);
            return EXIT_FAILURE;
        }

        config_kernel_memory = cargar_configuracion_memory(aConfig);

        inicializar_estructuras_kernel_memory();

        pthread_t thread_scheduler, thread_swap, thread_ms, thread_cpu;

        // Hilos para conexiones únicas
        pthread_create(&thread_scheduler, NULL, atender_hilo_kernel_scheduler, NULL);
        pthread_create(&thread_swap, NULL, atender_hilo_swap, NULL);

        // Hilos servidores para conexiones múltiples
        pthread_create(&thread_ms, NULL, servidor_memory_stick, NULL);
        pthread_create(&thread_cpu, NULL, servidor_cpu, NULL);

        // Join para que el hilo principal no termine la ejecución del programa
        pthread_join(thread_scheduler, NULL);
        pthread_join(thread_swap, NULL);
        pthread_join(thread_ms, NULL);
        pthread_join(thread_cpu, NULL);

        config_destroy(aConfig);
        log_destroy(logger);
        
    return 0;
}

// =========================================================
// MÓDULOS DE CONEXIONES MÚLTIPLES
// =========================================================

void* servidor_memory_stick(void* arg){
    int kernel_memory_stick_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_MEMORY_STICK"));
    if (kernel_memory_stick_fd) log_info(logger, "Escuchando múltiples Memory Stick's");
    
    while(1) {
        // Reservamos memoria para el socket del cliente.
        int* socket_cliente = malloc(sizeof(int));
        *socket_cliente = escucharPuerto(kernel_memory_stick_fd);
        
        if (*socket_cliente == -1){
            log_error(logger, "ERROR, fallo al conectar un Memory Stick");
            free(socket_cliente);
        } else {
            log_info(logger, "Nuevo Memory Stick conectado");
            pthread_t hilo_cliente;
            pthread_create(&hilo_cliente, NULL, atender_cliente_memory_stick, (void*) socket_cliente);
            pthread_detach(hilo_cliente);
            free(socket_cliente); //creo que hay que liberarlo en atender_cliente_memory_stick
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
        
        if(*socket_cliente == -1){
            log_error(logger, "ERROR, fallo al conectar una CPU");
        }else{
            log_info(logger, "Nueva CPU conectada");
            pthread_t hilo_cliente;
            pthread_create(&hilo_cliente, NULL, atender_cliente_cpu, (void*) socket_cliente);
            pthread_detach(hilo_cliente);
            free(socket_cliente); //creo que hay que liberarlo en atender_cliente_cpu
        }
        
    }
    return NULL;
}



