#ifndef COMUNICACION_H_
#define COMUNICACION_H_

// #include "operaciones_memoria.h" 
#include <stdio.h>
#include <stdlib.h>
#include "utils.h"


extern t_log* logger;
extern t_config* aConfig;

typedef enum {
    PEDIDO_INSTRUCCIONES = 1,
    PEDIDO_ESPACIO_LIBRE = 2,
    PEDIDO_LECTURA = 3,
    PEDIDO_ESCRITURA = 4,
} op_code;

// Prototipos para manejar a cada cliente de MULTIPLES conexiones
void* atender_cliente_cpu(void* arg);
void* atender_hilo_swap(void* arg);
void* atender_hilo_kernel_scheduler(void* arg);
void* atender_cliente_memory_stick(void* arg);

// Ver si me sirve para más adelante
void atender_peticion_cpu(int cod_op, int socket_actual, t_log* logger);
void atender_peticion_kernel_scheduler(int cod_op, int socket_actual, t_log* logger);
#endif