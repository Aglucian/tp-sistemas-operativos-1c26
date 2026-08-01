#ifndef PLANIFICACION_H_
#define PLANIFICACION_H_

#include <time.h>
#include <stdbool.h>
#include <semaphore.h>
#include <pthread.h>
#include <commons/collections/list.h>
#include <commons/collections/queue.h>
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
    char* path;
    t_estado estado;
    int prioridad_actual;
    int prioridad_inicial;
    time_t tiempo_estado;
    int pid_padre;
} t_pcb;

typedef struct {
    char*    nombre;
    t_pcb*   duenio;
    t_queue* cola_espera;
} t_mutex;

extern t_log* logger;
extern t_config_kernel_scheduler config_kernel_scheduler;
extern t_list *cola_new, *cola_ready, *cola_exec, *cola_susp_block, *cola_susp_ready;
extern t_list** colas_ready_multinivel;
extern pthread_mutex_t mutex_cola_new, mutex_cola_ready, mutex_cola_exec, mutex_cola_susp_block, mutex_cola_susp_ready, mutex_init_procesos;
extern pthread_mutex_t* mutex_cola_ready_multinivel;
extern sem_t sem_procesos_en_new, sem_procesos_en_ready, sem_cpus_disponibles;
extern int init_procesos;
extern pthread_mutex_t mutex_cpus;
extern t_list* cpus;
extern t_list* mutexes;
extern pthread_mutex_t mutex_mutexes;
extern t_list* cola_procesos_esperando_hijo;
extern pthread_mutex_t mutex_cola_esperando_hijo;

t_pcb* crear_proceso(char* path, int prioridad, int pid_padre);
void* planificador_largo_plazo(void* args);
void* planificador_corto_plazo(void* args);
char* estado_a_string(t_estado estado);
void cambiar_estado_proceso(t_pcb* proceso, t_estado nuevo_estado);
void encolar_proceso_en_ready(t_pcb* proceso);
t_pcb* proximo_proceso_a_ejecutar();
void finalizar_proceso(t_pcb* proceso, char* motivo);
void devolver_a_ready(t_pcb* proceso);
bool aplica_quantum(t_pcb* proceso);
void* timer_quantum(void* args_quantum);
void suspender_proceso(t_pcb* proceso);
void* timer_suspension(void* arg);
void iniciar_timer_suspension(t_pcb* proceso);
t_pcb* buscar_en_cola_por_pid(t_list* cola, uint32_t pid);
void bloquear_proceso(t_pcb* proceso);
void dessuspender_proceso();
void crear_mutex(char* nombre);
t_mutex* buscar_mutex_por_nombre(char* nombre);
void reubicar_en_ready(t_pcb* proceso);
void devolver_al_inicio_de_ready(t_pcb* proceso);
void finalizar_lista(t_list* lista);

#endif
