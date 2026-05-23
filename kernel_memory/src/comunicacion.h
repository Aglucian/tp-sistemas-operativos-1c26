#ifndef COMUNICACION_H_
#define COMUNICACION_H_
// #include "operaciones_memoria.h" 
#include "utilidades.h"

extern t_log* logger;
extern t_config* aConfig;

typedef enum {
    PEDIDO_INSTRUCCIONES = 1,
    PEDIDO_ESPACIO_LIBRE = 2,
    PEDIDO_LECTURA = 3,
    PEDIDO_ESCRITURA = 4,
} op_code;

void* atender_cliente_cpu(void* arg);

#endif