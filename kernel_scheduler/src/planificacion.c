#include "planificacion.h"
#include "comunicacion.h"

void crear_proceso(char* path, int prioridad) {
    t_pcb* nuevo_proceso = malloc(sizeof(t_pcb));
    pthread_mutex_lock(&mutex_init_procesos);
    nuevo_proceso->pid = init_procesos++;
    pthread_mutex_unlock(&mutex_init_procesos);

    nuevo_proceso->estado = NEW;
    nuevo_proceso->prioridad_actual = prioridad;
    nuevo_proceso->prioridad_inicial = prioridad;
    nuevo_proceso->tiempo_estado = time(NULL);

    pthread_mutex_lock(&mutex_cola_new);
    list_add(cola_new, nuevo_proceso);
    pthread_mutex_unlock(&mutex_cola_new);
    sem_post(&sem_procesos_en_new);

    log_info(logger, "## (%d) Se crea el proceso - Estado: NEW", nuevo_proceso->pid);
}

void* planificador_largo_plazo(void* args) {
    while (1) {
        sem_wait(&sem_procesos_en_new);
        pthread_mutex_lock(&mutex_cola_new);
        t_pcb* proceso = list_remove(cola_new, 0);
        pthread_mutex_unlock(&mutex_cola_new);

        cambiar_estado_proceso(proceso, READY);
        encolar_proceso_en_ready(proceso);
    }

    return NULL;
}

void* planificador_corto_plazo(void* args) {
    while (1) {
        sem_wait(&sem_procesos_en_ready);
        sem_wait(&sem_cpus_disponibles);

        t_pcb* proceso = proximo_proceso_a_ejecutar();
        t_cpu* cpu = asignar_cpu_libre(proceso);
        cambiar_estado_proceso(proceso, EXEC);

        pthread_mutex_lock(&mutex_cola_exec);
        list_add(cola_exec, proceso);
        pthread_mutex_unlock(&mutex_cola_exec);

        t_ejecutar_proceso mensaje = { .pid = proceso->pid };
        enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &mensaje, sizeof(t_ejecutar_proceso));

        if (aplica_quantum(proceso)) {
            t_args_quantum* args = malloc(sizeof(t_args_quantum));
            args->cpu = cpu;
            args->proceso = proceso;

            pthread_t hilo_quantum;
            pthread_create(&hilo_quantum, NULL, timer_quantum, args);
            pthread_detach(hilo_quantum);
        }
    }

    return NULL;
}

void encolar_proceso_en_ready(t_pcb* proceso) {
    if (strcmp(config_kernel_scheduler.planification_algorithm, "CMN") == 0) {
        int prioridad = proceso->prioridad_actual;
        pthread_mutex_lock(&mutex_cola_ready_multinivel[prioridad]);
        list_add(colas_ready_multinivel[prioridad], proceso);
        pthread_mutex_unlock(&mutex_cola_ready_multinivel[prioridad]);
    }
    else {
        pthread_mutex_lock(&mutex_cola_ready);
        list_add(cola_ready, proceso);
        pthread_mutex_unlock(&mutex_cola_ready);
    }

    sem_post(&sem_procesos_en_ready);
}

void devolver_a_ready(t_pcb* proceso) {
    pthread_mutex_lock(&mutex_cola_exec);
    list_remove_element(cola_exec, proceso);
    pthread_mutex_unlock(&mutex_cola_exec);

    cambiar_estado_proceso(proceso, READY);
    encolar_proceso_en_ready(proceso);
}

t_pcb* proximo_proceso_a_ejecutar() {
    if (strcmp(config_kernel_scheduler.planification_algorithm, "CMN") == 0) {
        for (int i = 0; i < config_kernel_scheduler.queues_quantity; i++) {
            pthread_mutex_lock(&mutex_cola_ready_multinivel[i]);
            if (!list_is_empty(colas_ready_multinivel[i])) {
                t_pcb* proceso = list_remove(colas_ready_multinivel[i], 0);
                pthread_mutex_unlock(&mutex_cola_ready_multinivel[i]);
                return proceso;
            }
            pthread_mutex_unlock(&mutex_cola_ready_multinivel[i]);
        }
    } else {
        pthread_mutex_lock(&mutex_cola_ready);
        if (!list_is_empty(cola_ready)) {
            t_pcb* proceso = list_remove(cola_ready, 0);
            pthread_mutex_unlock(&mutex_cola_ready);
            return proceso;
        }
        pthread_mutex_unlock(&mutex_cola_ready);
    }

    return NULL;
}

void finalizar_proceso(t_pcb* proceso, char* motivo) {
    pthread_mutex_lock(&mutex_cola_exec);
    list_remove_element(cola_exec, proceso);
    pthread_mutex_unlock(&mutex_cola_exec);

    t_finalizar_proceso mensaje = { .pid = proceso->pid };
    pthread_mutex_lock(&mutex_kernel_memory);
    enviar_mensaje(conexion_kernel_memory, OPCODE_FINISH_PROCESS, &mensaje, sizeof(mensaje));
    pthread_mutex_unlock(&mutex_kernel_memory);

    cambiar_estado_proceso(proceso, EXIT_PROCESS);
    log_info(logger, "## (%d) finalizó su ejecución con motivo de %s", proceso->pid, motivo);

    free(proceso);
}

bool aplica_quantum(t_pcb* proceso) {
    if (strcmp(config_kernel_scheduler.planification_algorithm, "RR") == 0) {
        return true;
    } else if (strcmp(config_kernel_scheduler.planification_algorithm, "CMN") == 0) {
        return strcmp(config_kernel_scheduler.queues_algorithms[proceso->prioridad_actual], "RR") == 0;
    } else {
        return false;
    }
}

void* timer_quantum(void* args) {
    t_args_quantum* args_quantum = (t_args_quantum*) args;

    usleep(config_kernel_scheduler.rr_quantum * 1000);

    pthread_mutex_lock(&mutex_cpus);
    if (args_quantum->cpu->proceso_ejecutando == args_quantum->proceso) {
        t_interrupcion mensaje = { .tipo = INTERRUPT_QUANTUM };
        enviar_mensaje(args_quantum->cpu->socket, OPCODE_INTERRUPT, &mensaje, sizeof(mensaje));
    }
    pthread_mutex_unlock(&mutex_cpus);

    free(args);
    return NULL;
}

char* estado_a_string(t_estado estado) {
    switch (estado) {
        case NEW:
            return "NEW";
        case READY:
            return "READY";
        case EXEC:
            return "EXEC";
        case BLOCKED:
            return "BLOCK";
        case SUSPENDED_BLOCKED:
            return "SUSP. BLOCK";
        case SUSPENDED_READY:
            return "SUSP. READY";
        case EXIT_PROCESS:
            return "EXIT";
        default:
            return "UNKNOWN";
    }
}

void cambiar_estado_proceso(t_pcb* proceso, t_estado nuevo_estado) {
    log_info(logger, "## (%d) Pasa del estado %s al estado %s", proceso->pid, estado_a_string(proceso->estado), estado_a_string(nuevo_estado));
    proceso->estado = nuevo_estado;
    proceso->tiempo_estado = time(NULL);
}