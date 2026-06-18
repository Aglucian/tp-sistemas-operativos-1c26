#ifndef MEMORY_STICK_H_
#define MEMORY_STICK_H_

#include <utils/herramientas.h>
#include <utils/socket.h>
#include <stdint.h>

//estructura para config
typedef struct{
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* puerto_escucha;
    int memory_delay;
    char* log_level;
}t_config_memory_stick;

// estructura para pasar datos a los hilos de CPU
typedef struct {
    int socket_cliente;
    int id_cpu;
    t_log* logger;
    void* memoria_principal; // puntero a malloc()
    t_config_memory_stick* config;
    int tamano_memoria;
    pthread_mutex_t* mutex_memoria;
}t_hilo_cpu_args;

t_config_memory_stick cargar_configuracion (t_config* config);
void atender_cliente_cpu(t_hilo_cpu_args*);

#endif
