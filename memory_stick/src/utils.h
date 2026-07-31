#ifndef MEMORY_STICK_H_
#define MEMORY_STICK_H_

#include <utils/herramientas.h>
#include <utils/socket.h>
#include <stdint.h>
#include <stdbool.h>

#define MAX_CPU_ID_LEN 32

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
    char id_cpu[MAX_CPU_ID_LEN + 1];
    t_log* logger;
    void* memoria_principal; // puntero a malloc()
    t_config_memory_stick* config;
    int tamano_memoria;
    pthread_mutex_t* mutex_memoria;
}t_hilo_cpu_args;

// estructura para pasar datos al hilo de Kernel Memory
typedef struct {
    int socket_kernel_memory;
    t_log* logger;
    void* memoria_principal;
    t_config_memory_stick* config;
    int tamano_memoria;
    pthread_mutex_t* mutex_memoria;
}t_hilo_kernel_memory_args;

t_config_memory_stick cargar_configuracion (t_config* config);
void* atender_cliente_cpu(void* arg);
void* atender_kernel_memory(void* arg);
bool enviar_mensaje_memory_stick(int socket,uint32_t opcode,const void* payload,uint32_t payload_size);
void atender_operaciones_memoria(int socket,const char* id_cpu,bool es_kernel_memory,t_log* logger,void* memoria_principal,
    int tamano_memoria,int memory_delay,pthread_mutex_t* mutex_memoria);

#endif
