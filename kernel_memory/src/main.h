#ifndef KERNER_MEMORY_MAIN_H_
#define KERNER_MEMORY_MAIN_H_

#include <utils/utilidades.h>
#include "comunicacion.h"

// Prototipos de funciones de hilos UNICAS conexiones
void* servidor_memory_stick(void* arg);
void* servidor_cpu(void* arg);
void destruir_memory_stick(void* elemento);

#endif