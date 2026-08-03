#include <utils/socket.h>
#include "main.h"

int main(int argc, char* argv[]) {
        
    // ./bin/kernel_memory [Archivo Config]
    if (argc != 2) {
        fprintf(stderr,"Uso: %s [Archivo Config]\n",argv[0]);

        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];

    logger = iniciar_logger("tp_requiemSO.log", "log_kernel_memory");
    if (logger == NULL) return EXIT_FAILURE;

    aConfig = iniciar_config(ruta_config);

    if (aConfig == NULL) {
        log_error(logger,"No se pudo abrir el archivo de configuración: %s",ruta_config);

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

        list_destroy_and_destroy_elements(memory_sticks, destruir_memory_stick);
        memory_sticks = NULL;
        pthread_mutex_destroy(&mutex_memory_sticks);

        list_destroy(cpus_conectadas);
        cpus_conectadas = NULL;
        pthread_mutex_destroy(&mutex_cpus_conectadas);

        config_destroy(aConfig);
        log_destroy(logger);
        
    return 0;
}

// =========================================================
// MÓDULOS DE CONEXIONES MÚLTIPLES
// =========================================================

void* servidor_memory_stick(void* arg){
    int kernel_memory_stick_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_MEMORY_STICK"));
    if (kernel_memory_stick_fd) log_info(logger, "Escuchando múltiples Memory Stick's");
    
    while(1) {
        // Reservamos memoria para el socket del cliente.
        int* socket_cliente = malloc(sizeof(int));

        if (socket_cliente == NULL) {
            log_error(logger, "No se pudo reservar el argumento para atender Memory Stick");
            continue;
        }

        *socket_cliente = escucharPuerto(kernel_memory_stick_fd);
        
        if (*socket_cliente == -1){
            log_error(logger, "ERROR, fallo al conectar un Memory Stick");
            free(socket_cliente);
        } else {
            log_info(logger, "Nuevo Memory Stick conectado");
            pthread_t hilo_cliente;
            int resultado_hilo = pthread_create(
                &hilo_cliente,
                NULL,
                atender_cliente_memory_stick,
                (void*) socket_cliente
            );

            if (resultado_hilo == 0) {
                pthread_detach(hilo_cliente);
            } else {
                log_error(logger, "No se pudo crear el hilo para atender Memory Stick");
                close(*socket_cliente);
                free(socket_cliente);
            }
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
            free(socket_cliente);
        }else{
            log_info(logger, "Nueva CPU conectada");
            pthread_t hilo_cliente;
            pthread_create(&hilo_cliente, NULL, atender_cliente_cpu, (void*) socket_cliente);
            pthread_detach(hilo_cliente);
        }
        
    }
    return NULL;
}

void destruir_memory_stick(void* elemento) {
    t_memory_stick* memory_stick = elemento;

    if (memory_stick->disponible && memory_stick->socket >= 0) {
        close(memory_stick->socket);
    }

    pthread_mutex_destroy(&memory_stick->mutex_socket);
    free(memory_stick);
}



