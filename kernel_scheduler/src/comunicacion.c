#include "comunicacion.h"


void* servidor_cpu(void* arg){
    uint32_t opcode;
    void* payload;
    uint32_t tamanio_payload;
    int socket_servidor = crear_servidor(config_kernel_scheduler.puerto_cpu, logger);

    while(1) {
        int socket_cpu = accept(socket_servidor, NULL, NULL);
        recibir_mensaje(socket_cpu, &opcode, &payload, &tamanio_payload);

        if (opcode != OP_HANDSHAKE_CPU_KS) {
            log_error(logger, "Handshake inesperado de CPU: 0x%04X", opcode);
            free(payload);
            close(socket_cpu);
            continue;
        }

        enviar_mensaje(socket_cpu, OP_ACK, NULL, 0); 

        t_cpu* cpu = malloc(sizeof(t_cpu));
        t_cpu_identificacion* cpu_identificacion = (t_cpu_identificacion*) payload;
        
        strcpy(cpu->id, cpu_identificacion->cpu_id);
        cpu->socket = socket_cpu;
        cpu->proceso_ejecutando = NULL;

        pthread_mutex_lock(&mutex_cpus);
        list_add(cpus, cpu);
        pthread_mutex_unlock(&mutex_cpus);
        sem_post(&sem_cpus_disponibles);

        log_info(logger, "## CPU %s Conectada", cpu->id);

        pthread_t thread_cpu;
        pthread_create(&thread_cpu, NULL, (void*) manejar_cpu, cpu);

        pthread_detach(thread_cpu);

        free(payload);
    }
}

t_cpu* asignar_cpu_libre(t_pcb* proceso) {
    pthread_mutex_lock(&mutex_cpus);
    for (int i = 0; i < list_size(cpus); i++) {
        t_cpu* cpu = list_get(cpus, i);
        if (cpu->proceso_ejecutando == NULL) {
            cpu->proceso_ejecutando = proceso;
            pthread_mutex_unlock(&mutex_cpus);
            return cpu;
        }
    }
    pthread_mutex_unlock(&mutex_cpus);
    return NULL;
}

void* manejar_cpu(void* arg) {
    t_cpu* cpu = (t_cpu*) arg;
    while (1) {
        uint32_t opcode, tamanio_payload;
        void* payload;
        if (recibir_mensaje(cpu->socket, &opcode, &payload, &tamanio_payload) <= 0) {
            log_info(logger, "## CPU %s Desconectada", cpu->id);
            pthread_mutex_lock(&mutex_cpus);
            list_remove_element(cpus, cpu);
            pthread_mutex_unlock(&mutex_cpus);
            close(cpu->socket);
            free(cpu);
            break;
        }
        if (opcode == OPCODE_PROCESS_RETURNED) {
            t_proceso_devuelto* proceso_devuelto = (t_proceso_devuelto*) payload;

            t_pcb* proceso = cpu->proceso_ejecutando;

            if (proceso == NULL) {
                log_error(logger, "## CPU %s devolvió un proceso sin tener ninguno asignado", cpu->id);
                free(payload);
                continue;
            }

            if (proceso->pid != proceso_devuelto->pid) {
                log_error(logger, "## CPU %s devolvió un proceso inesperado: %d", cpu->id, proceso_devuelto->pid);
                free(payload);
                continue;
            }

            pthread_mutex_lock(&mutex_cpus);
            cpu->proceso_ejecutando = NULL;
            pthread_mutex_unlock(&mutex_cpus);
            sem_post(&sem_cpus_disponibles);

            if (strcmp(proceso_devuelto->motivo, "EXIT") == 0 || strcmp(proceso_devuelto->motivo, "SEG_FAULT") == 0) {
                finalizar_proceso(proceso, proceso_devuelto->motivo);
            } else if (strcmp(proceso_devuelto->motivo, "INTERRUPT_QUANTUM") == 0) {
                log_info(logger, "## (%d) - Desalojado por fin de quantum", proceso->pid);
                devolver_a_ready(proceso);
            } else if (strcmp(proceso_devuelto->motivo, "INTERRUPT_PREEMPTION") == 0) {
                // TODO: log_info(logger, "## (%d) Prioridad: %d - Desalojado por cola más prioritaria por el proceso %d con prioridad %d", proceso->pid, proceso->prioridad_actual, proceso->pid, proceso->prioridad_actual);
                devolver_a_ready(proceso);
            } else if (strcmp(proceso_devuelto->motivo, "INTERRUPT_COMPACTATION") == 0) {
                log_info(logger, "## (%d) - Desalojado por compactación de memoria", proceso->pid);
                devolver_a_ready(proceso);
            } else {
                log_warning(logger, "Motivo todavía no implementado: %s", proceso_devuelto->motivo);
            }
        }
        free(payload);
    }
    return NULL;
}