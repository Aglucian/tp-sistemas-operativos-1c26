#ifndef MEMORY_STICK_H_
#define MEMORY_STICK_H_

#include <utils/herramientas.h>
#include <utils/socket.h>
#include <stdint.h>
#include <stdbool.h>

#define OPCODE_ACK 0x00FF
#define OPCODE_MS_READ 0x0401
#define OPCODE_MS_READ_RSP 0x0402
#define OPCODE_MS_WRITE 0x0403
#define OPCODE_KM_MS_READ 0x0501
#define OPCODE_KM_MS_READ_RSP 0x0502
#define OPCODE_KM_MS_WRITE 0x0503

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
void atender_cliente_cpu(t_hilo_cpu_args*);
void atender_kernel_memory(t_hilo_kernel_memory_args*);
static void atender_operaciones_memoria();

#endif
