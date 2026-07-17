#ifndef COMUNICACION_H_
#define COMUNICACION_H_

// #include "operaciones_memoria.h" 
#include <stdio.h>
#include <stdlib.h>
#include "utils.h" // Utils general
#include <utils.h> // Utils kernel memory


extern t_log* logger;
extern t_config* aConfig;

// Prototipos para manejar a cada cliente de MULTIPLES conexiones
void* atender_hilo_kernel_scheduler(void* arg);
void atender_peticion_kernel_scheduler(int cod_op, int socket_actual, t_log* logger);

void* atender_cliente_cpu(void* arg);
void atender_peticion_cpu(int cod_op, int socket_actual, t_log* logger);

void* atender_hilo_swap(void* arg);

void* atender_cliente_memory_stick(void* arg);
void registrar_memory_stick(int socket, uint32_t tamanio);
void manejar_desconexion_memory_stick(int socket);
void agregar_hueco_libre(uint32_t base, uint32_t tamanio);
bool enviar_codigo_al_scheduler(int32_t codigo);
void notificar_memoria_disponible_al_scheduler();
void notificar_memoria_corrupta_al_scheduler();

#endif