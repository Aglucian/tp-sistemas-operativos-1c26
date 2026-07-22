#include "comunicacion.h"

t_respuesta_memoria respuesta_memoria;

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

void* escuchar_kernel_memory(void* arg) {
    uint32_t opcode, tamanio_payload;
    void* payload;

    while (recibir_mensaje(conexion_kernel_memory, &opcode, &payload, &tamanio_payload) > 0) {
        if (es_notificacion(opcode)) {
            manejar_notificacion(opcode, payload);
            free(payload);
        } else {
            respuesta_memoria.opcode = opcode;
            respuesta_memoria.payload = payload;
            respuesta_memoria.tamanio = tamanio_payload;
            sem_post(&sem_respuesta_memoria);
        }
    }
    return NULL;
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

void liberar_cpu(t_cpu* cpu) {
    pthread_mutex_lock(&mutex_cpus);
    cpu->proceso_ejecutando = NULL;
    pthread_mutex_unlock(&mutex_cpus);
    sem_post(&sem_cpus_disponibles);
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

            if (strcmp(proceso_devuelto->motivo, "EXIT") == 0 || strcmp(proceso_devuelto->motivo, "SEG_FAULT") == 0) {
                liberar_cpu(cpu);
                finalizar_proceso(proceso, proceso_devuelto->motivo);
            } else if (strcmp(proceso_devuelto->motivo, "INTERRUPT_QUANTUM") == 0) {
                log_info(logger, "## (%d) - Desalojado por fin de quantum", proceso->pid);
                liberar_cpu(cpu);
                devolver_a_ready(proceso);
            } else if (strcmp(proceso_devuelto->motivo, "INTERRUPT_PREEMPTION") == 0) {
                // TODO: log_info(logger, "## (%d) Prioridad: %d - Desalojado por cola más prioritaria por el proceso %d con prioridad %d", proceso->pid, proceso->prioridad_actual, proceso->pid, proceso->prioridad_actual);
                liberar_cpu(cpu);
                devolver_a_ready(proceso);
            } else if (strcmp(proceso_devuelto->motivo, "INTERRUPT_COMPACTATION") == 0) {
                log_info(logger, "## (%d) - Desalojado por compactación de memoria", proceso->pid);
                liberar_cpu(cpu);
                devolver_a_ready(proceso);
            } else if (strcmp(proceso_devuelto->motivo, "SYSCALL") == 0) {
                atender_syscall(cpu, proceso);
            } else {
                log_warning(logger, "Motivo todavía no implementado: %s", proceso_devuelto->motivo);
            }
        }
        free(payload);
    }
    return NULL;
}

void atender_syscall(t_cpu* cpu, t_pcb* proceso) {
    uint32_t opcode, tamanio_payload;
    void* payload;

    if (recibir_mensaje(cpu->socket, &opcode, &payload, &tamanio_payload) <= 0) {
        log_error(logger, "Error recibiendo la syscall de la CPU %s", cpu->id);
        return;
    }

    switch (opcode)
    {
    case OPCODE_SYSCALL_INIT_PROC: {
        t_syscall_init_proc* syscall_init_proc = (t_syscall_init_proc*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: INIT_PROC", proceso->pid);

        crear_proceso(syscall_init_proc->path, syscall_init_proc->prioridad);

        t_ejecutar_proceso mensaje = { .pid = proceso->pid };
        enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &mensaje, sizeof(mensaje));
        break;
    }
    case OPCODE_SYSCALL_MEM_FREE: {
        t_syscall_mem_free* syscall_mem_free = (t_syscall_mem_free*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: MEM_FREE", proceso->pid);

        t_eliminar_segmento mensaje = { .pid = syscall_mem_free->pid, .segment_id = syscall_mem_free->segment_id};

        pthread_mutex_lock(&mutex_kernel_memory);
        enviar_mensaje(conexion_kernel_memory, OPCODE_DELETE_SEGMENT, &mensaje, sizeof(mensaje));
        sem_wait(&sem_respuesta_memoria);
        t_respuesta_memoria respuesta = respuesta_memoria;
        pthread_mutex_unlock(&mutex_kernel_memory);

        if (respuesta.opcode != OP_ACK) {
            log_error(logger, "Memory no confirmo el MEM_FREE del PID %d", proceso->pid);
        }
        free (respuesta.payload);

        t_ejecutar_proceso ejecutar = { .pid = proceso->pid};
        enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));
        break;
    }

    case OPCODE_SYSCALL_MEM_ALLOC: {
        t_syscall_mem_alloc* syscall_mem_alloc = (t_syscall_mem_alloc*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: MEM_ALLOC", proceso->pid);

        t_crear_segmento mensaje = { .pid = syscall_mem_alloc->pid, .segment_id = syscall_mem_alloc->segment_id, .tamanio = syscall_mem_alloc->tamanio};

        pthread_mutex_lock(&mutex_kernel_memory);
        enviar_mensaje(conexion_kernel_memory, OPCODE_CREATE_SEGMENT, &mensaje, sizeof(mensaje));
        sem_wait(&sem_respuesta_memoria);
        t_respuesta_memoria respuesta = respuesta_memoria;
        pthread_mutex_unlock(&mutex_kernel_memory);

        if (respuesta.opcode == OP_ACK) {
            free(respuesta.payload);
            t_ejecutar_proceso ejecutar = { .pid = proceso->pid};
            enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));
        } else if (respuesta.opcode == OPCODE_COMPACT_REQUIRED) {
            free(respuesta.payload);
            // TODO
            log_warning(logger, "Compactacion requerida");
        }
        break;
    }
    default:
        log_warning(logger, "Syscall todavía no implementada: %d", opcode);
        break;
    }

    free(payload);
}

void manejar_notificacion(uint32_t opcode, void* payload) {
    switch (opcode)
    {
    case OPCODE_MEMORY_CORRUPTED:
        // TODO: BSOD → finalizar todos los procesos y terminar el scheduler
        log_error(logger, "Memoria corrupta detectada");
        break;
    case OPCODE_NEW_MS_AVAILABLE: 
        // TODO: intentar des-suspender procesos
        log_info(logger, "Nuevo Memory Stick disponible");
        break;
    case OPCODE_COMPACT_FINISHED:
        // TODO: reanudar planificacion
        log_info(logger, "## Fin de compactación");
        break;
    default:
        break;
    }
}

bool es_notificacion(uint32_t opcode) {
    return opcode == OPCODE_MEMORY_CORRUPTED || opcode == OPCODE_NEW_MS_AVAILABLE || opcode == OPCODE_COMPACT_FINISHED;
}