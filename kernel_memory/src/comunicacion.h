#ifndef COMUNICACION_H_
#define COMUNICACION_H_

// #include "operaciones_memoria.h" 
#include <stdio.h>
#include <stdlib.h>
#include "utils.h" // Utils general
#include <utils.h> // Utils kernel memory
#include <utils/comunicacion_utils.h>


extern t_log* logger;
extern t_config* aConfig;

// Prototipos para manejar a cada cliente de MULTIPLES conexiones
void* atender_hilo_kernel_scheduler(void* arg);
void atender_peticion_kernel_scheduler(uint32_t cod_op, const void* payload, uint32_t payload_size, int socket_actual, t_log* logger);
void atender_confirmacion_compactacion(const void* payload, uint32_t payload_size, int socket, t_log* logger);

// Prototipos para manejar a cada cliente de MULTIPLES conexiones
void* atender_cliente_cpu(void* arg);
bool atender_peticion_cpu(uint32_t cod_op,const void* payload,uint32_t payload_size,int socket_actual,t_log* logger);
bool atender_handshake_cpu(int socket_cpu,const void* payload,uint32_t payload_size);
bool recibir_mensaje_cpu(int socket_cpu,uint32_t* opcode,void** payload,uint32_t* payload_size);

void* atender_hilo_swap(void* arg);

void* atender_cliente_memory_stick(void* arg);
bool registrar_memory_stick(int socket, uint32_t tamanio, uint32_t puerto_cpus);
void manejar_desconexion_memory_stick(int socket);
void agregar_hueco_libre(uint32_t base, uint32_t tamanio);
bool enviar_al_scheduler(uint32_t opcode, const void* payload, uint32_t payload_size);
void notificar_memoria_disponible_al_scheduler();
void notificar_memoria_corrupta_al_scheduler();

// Notificación de nuevo Memory Stick a CPUs
#define OPCODE_NEW_MS_INFO 0x0901
void notificar_nuevo_ms_a_cpus(uint32_t base, uint32_t tamanio, uint32_t puerto_cpus);
void notificar_todos_los_ms_a_cpu(int socket_cpu);
void registrar_cpu(int socket);
void desregistrar_cpu(int socket);

#endif
