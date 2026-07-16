#ifndef PLANIFICACION_H_
#define PLANIFICACION_H_

#include <time.h>
#include <stdbool.h>
#include <semaphore.h>
#include <pthread.h>
#include <commons/collections/list.h>
#include "main.h"

typedef enum {
    NEW,
    READY,
    EXEC,
    BLOCKED,
    SUSPENDED_BLOCKED,
    SUSPENDED_READY,
    EXIT_PROCESS
} t_estado;

typedef struct {
    int pid;
    t_estado estado;
    int prioridad_actual;
    int prioridad_inicial;
    time_t tiempo_estado;
} t_pcb;

typedef struct {
    t_cpu* cpu;
    t_pcb* proceso;
} t_args_quantum;

extern t_log* logger;
extern t_config_kernel_scheduler config_kernel_scheduler;
extern t_list *cola_new, *cola_ready, *cola_exec;
extern t_list** colas_ready_multinivel;
extern pthread_mutex_t mutex_cola_new, mutex_cola_ready, mutex_cola_exec, mutex_init_procesos;
extern pthread_mutex_t* mutex_cola_ready_multinivel;
extern sem_t sem_procesos_en_new, sem_procesos_en_ready, sem_cpus_disponibles;
extern int init_procesos;
extern pthread_mutex_t mutex_cpus;
extern t_list* cpus;

void crear_proceso(char* path, int prioridad);
void* planificador_largo_plazo(void* args);
void* planificador_corto_plazo(void* args);
char* estado_a_string(t_estado estado);
void cambiar_estado_proceso(t_pcb* proceso, t_estado nuevo_estado);
void encolar_proceso_en_ready(t_pcb* proceso);
t_pcb* proximo_proceso_a_ejecutar();
void finalizar_proceso(t_pcb* proceso, char* motivo);
bool aplica_quantum(t_pcb* proceso);
void* timer_quantum(void* args_quantum);

#endif