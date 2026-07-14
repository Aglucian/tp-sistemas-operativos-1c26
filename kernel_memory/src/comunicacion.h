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

void* atender_cliente_cpu(void* arg);
void* atender_hilo_swap(void* arg);
void* atender_hilo_kernel_scheduler(void* arg);
void* atender_cliente_memory_stick(void* arg);
#endif