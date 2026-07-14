#ifndef KERNER_MEMORY_MAIN_H_
#define KERNER_MEMORY_MAIN_H_

#include <utils/utilidades.h>
#include "comunicacion.h"
#include "utils.h"


void* conectarseConKerner_Scheduler();
void* conectarseConSwap();

// Prototipos de funciones de hilos
void* antender_hilo_kernel_scheduler(void* arg);
void* atender_hilo_swap(void* arg);
void* servidor_memory_stick(void* arg);
void* servidor_cpu(void* arg);


// Prototipos para manejar a cada cliente de multiples conexiones
void* atender_cliente_memory_stick(void* arg);
void* atender_cliente_cpu(void* arg);

#endif