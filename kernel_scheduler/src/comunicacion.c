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

void* servidor_io (void* arg) {
    uint32_t opcode;
    void* payload;
    uint32_t tamanio_payload;
    int socket_servidor = crear_servidor(config_kernel_scheduler.puerto_io, logger);

    while(1) {
        int socket_io = accept(socket_servidor, NULL, NULL);
        recibir_mensaje(socket_io, &opcode, &payload, &tamanio_payload);

        if (opcode != OP_HANDSHAKE_IO) {
            log_error(logger, "Handshake inesperado de IO: 0x%04X", opcode);
            free(payload);
            close(socket_io);
            continue;
        }

        enviar_mensaje(socket_io, OP_ACK, NULL, 0); 

        t_io* io = malloc(sizeof(t_io));
        t_io_identificacion* io_identificacion = (t_io_identificacion*) payload;
        
        strcpy(io->tipo, io_identificacion->tipo);
        io->socket = socket_io;
        io->ocupada = false;
        io->proceso_actual = NULL;

        pthread_mutex_lock(&mutex_ios);
        list_add(ios, io);
        pthread_mutex_unlock(&mutex_ios);

        log_info(logger, "## IO %s Conectada", io->tipo);

        pthread_t thread_io;
        pthread_create(&thread_io, NULL, (void*) manejar_io, io);

        pthread_detach(thread_io);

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

    respuesta_memoria = (t_respuesta_memoria) {
        .opcode = 0,
        .payload = NULL,
        .tamanio = 0
    };
    sem_post(&sem_respuesta_memoria);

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
                log_info(logger, "## (%d) Prioridad: %d - Desalojado por cola más prioritaria por el proceso %d con prioridad %d", proceso->pid, proceso->prioridad_actual, proceso->pid, proceso->prioridad_actual);
                liberar_cpu(cpu);
                devolver_a_ready(proceso);
            } else if (strcmp(proceso_devuelto->motivo, "INTERRUPT_COMPACTATION") == 0) {
                log_info(logger, "## (%d) - Desalojado por compactación de memoria", proceso->pid);
                liberar_cpu(cpu);
                devolver_al_inicio_de_ready(proceso);
                sem_post(&sem_cpus_desalojadas);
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

t_io* buscar_io_libre(char* tipo, t_pcb* proceso) {
    pthread_mutex_lock(&mutex_ios);
    for (int i =0; i < list_size(ios); i++) {
        t_io* io = list_get(ios, i);
        if (strcmp(io->tipo, tipo) == 0 && !io->ocupada) {
            io->ocupada = true;
            io->proceso_actual = proceso;
            pthread_mutex_unlock(&mutex_ios);
            return io;
        }
    }
    pthread_mutex_unlock(&mutex_ios);
    return NULL;
}

void* manejar_io(void* arg) {
    t_io* io = (t_io*) arg;
    while (1) {
        uint32_t opcode, tamanio;
        void* payload;
        if (recibir_mensaje(io->socket, &opcode, &payload, &tamanio) <= 0) {
            log_info(logger, "## IO %s Desconectada", io->tipo);
            pthread_mutex_lock(&mutex_ios);
            list_remove_element(ios, io);
            pthread_mutex_unlock(&mutex_ios);
            close(io->socket);
            free(io);
            break;
        }

        t_pcb* proceso = io->proceso_actual;

        if (proceso == NULL) {
            log_warning(logger, "IO %s notificó sin proceso asignado", io->tipo);
            free(payload);
            continue;
        }

        if (opcode == OPCODE_IO_STDIN_RSP) {
            t_io_stdin_respuesta* rsp = (t_io_stdin_respuesta*) payload;

            uint32_t size = sizeof(uint32_t) * 3 + rsp->tamanio_leido;
            void* buffer = malloc(size);
            uint32_t offset = 0;
            memcpy((char*)buffer + offset, &proceso->pid, sizeof(uint32_t));
            offset += sizeof(uint32_t);
            memcpy((char*)buffer + offset, &io->direccion_stdin, sizeof(uint32_t));
            offset += sizeof(uint32_t);
            memcpy((char*)buffer + offset, &rsp->tamanio_leido, sizeof(uint32_t));
            offset += sizeof(uint32_t);
            memcpy((char*)buffer + offset, rsp->datos, rsp->tamanio_leido);

            t_respuesta_memoria respuesta = consultar_memoria(OPCODE_WRITE_MEMORY, buffer, size);
            free(respuesta.payload);
            free(buffer);
        }

        pthread_mutex_lock(&mutex_cola_block);
        bool sigue_bloqueado = buscar_en_cola_por_pid(cola_block, proceso->pid) != NULL;
        if (sigue_bloqueado) {
            list_remove_element(cola_block, proceso);
        }
        pthread_mutex_unlock(&mutex_cola_block);

        pthread_mutex_lock(&mutex_ios);
        io->ocupada = false;
        io->proceso_actual = NULL;
        pthread_mutex_unlock(&mutex_ios);

        if (sigue_bloqueado) {
            log_info(logger, "## (%d) finalizó IO y pasa a READY", proceso->pid);

            cambiar_estado_proceso(proceso, READY);
            encolar_proceso_en_ready(proceso);
        } else {
            pthread_mutex_lock(&mutex_cola_susp_block);
            list_remove_element(cola_susp_block, proceso);
            pthread_mutex_unlock(&mutex_cola_susp_block);

            log_info(logger, "## (%d) finalizó IO y pasa a SUSP. READY", proceso->pid);
            cambiar_estado_proceso(proceso, SUSPENDED_READY);
            
            pthread_mutex_lock(&mutex_cola_susp_ready);
            list_add(cola_susp_ready, proceso);
            pthread_mutex_unlock(&mutex_cola_susp_ready);
        }

        free(payload);

        pthread_mutex_lock(&mutex_cola_espera_io);
        t_pedido_io* pedido = sacar_pedido_io_por_tipo(io->tipo);
        pthread_mutex_unlock(&mutex_cola_espera_io);

        if (pedido != NULL) {
            pthread_mutex_lock(&mutex_ios);
            io->ocupada = true;
            io->proceso_actual = pedido->proceso;
            io->direccion_stdin = pedido->direccion_stdin;
            pthread_mutex_unlock(&mutex_ios);

            enviar_mensaje(io->socket, pedido->opcode, pedido->payload, pedido->payload_size);
            free(pedido->payload);
            free(pedido);
        } 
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

        int pid_padre = proceso->pid;
        crear_proceso(syscall_init_proc->path, syscall_init_proc->prioridad);

        pthread_mutex_lock(&mutex_cola_new);
        t_pcb* hijo = list_get(cola_new, list_size(cola_new) - 1);
        pthread_mutex_unlock(&mutex_cola_new);
        if (hijo != NULL) {
            hijo->pid_padre = pid_padre;
        }

        pthread_mutex_lock(&mutex_cola_exec);
        list_remove_element(cola_exec, proceso);
        pthread_mutex_unlock(&mutex_cola_exec);

        pthread_mutex_lock(&mutex_cola_esperando_hijo);
        list_add(cola_procesos_esperando_hijo, proceso);
        pthread_mutex_unlock(&mutex_cola_esperando_hijo);

        pthread_mutex_lock(&mutex_cpus);
        cpu->proceso_ejecutando = NULL;
        pthread_mutex_unlock(&mutex_cpus);
        sem_post(&sem_cpus_disponibles);

        cambiar_estado_proceso(proceso, BLOCKED);
        log_info(logger, "## (%d) bloqueado esperando a su hijo", proceso->pid);
        break;
    }
    case OPCODE_SYSCALL_MEM_FREE: {
        t_syscall_mem_free* syscall_mem_free = (t_syscall_mem_free*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: MEM_FREE", proceso->pid);

        t_eliminar_segmento mensaje = { .pid = syscall_mem_free->pid, .segment_id = syscall_mem_free->segment_id};

        t_respuesta_memoria respuesta = consultar_memoria(OPCODE_DELETE_SEGMENT, &mensaje, sizeof(mensaje));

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

        t_respuesta_memoria respuesta = consultar_memoria(OPCODE_CREATE_SEGMENT, &mensaje, sizeof(mensaje));

        if (respuesta.opcode == OP_ACK) {
            free(respuesta.payload);
            t_ejecutar_proceso ejecutar = { .pid = proceso->pid};
            enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));
        } else if (respuesta.opcode == OPCODE_COMPACT_REQUIRED) {
            free(respuesta.payload);
            ejecutar_compactacion(cpu, proceso, mensaje);
            log_warning(logger, "Compactacion requerida");
        }
        break;
    }

    case OPCODE_SYSCALL_SLEEP: {
        t_syscall_sleep* syscall_sleep = (t_syscall_sleep*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: SLEEP", proceso->pid);

        liberar_cpu(cpu);
        bloquear_proceso(proceso);
        t_io_sleep mensaje = { .pid = proceso->pid, .tiempo_ms = syscall_sleep->tiempo_ms };
        gestionar_pedido_io("SLEEP", proceso, OPCODE_IO_SLEEP, &mensaje, sizeof(mensaje), 0);
        break;
    }

    case OPCODE_SYSCALL_STDOUT: {
        t_syscall_stdout* syscall_stdout = (t_syscall_stdout*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: STDOUT", proceso->pid);

        liberar_cpu(cpu);
        bloquear_proceso(proceso);

        t_leer_memoria pedido = { .pid = syscall_stdout->pid, .direccion_logica = syscall_stdout->direccion_logica, .tamanio = syscall_stdout->tamanio};
        t_respuesta_memoria respuesta = consultar_memoria(OPCODE_READ_MEMORY, &pedido, sizeof(pedido));
        t_leer_memoria_respuesta* datos = (t_leer_memoria_respuesta*) respuesta.payload;

        uint32_t size = sizeof(uint32_t) * 2 + datos->tamanio;
        void* buffer = malloc(size);
        uint32_t offset = 0;
        memcpy(buffer + offset, &proceso->pid, sizeof(uint32_t));
        offset += sizeof(uint32_t);
        memcpy(buffer + offset, &datos->tamanio, sizeof(uint32_t));
        offset += sizeof(uint32_t);
        memcpy(buffer + offset, datos->datos, datos->tamanio);

        gestionar_pedido_io("STDOUT", proceso, OPCODE_IO_STDOUT, buffer, size, 0);
        
        free(buffer);
        free(respuesta.payload);
        break;
    }

    case OPCODE_SYSCALL_STDIN: {
        t_syscall_stdin* syscall_stdin = (t_syscall_stdin*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: STDIN", proceso->pid);

        liberar_cpu(cpu);
        bloquear_proceso(proceso);
        t_io_stdin mensaje = { .pid = proceso->pid, .tamanio_a_leer = syscall_stdin->tamanio};
        gestionar_pedido_io("STDIN", proceso, OPCODE_IO_STDIN, &mensaje, sizeof(mensaje), syscall_stdin->direccion_logica);
        break;
    }

    case OPCODE_SYSCALL_MUTEX_CREATE: {
        t_syscall_mutex_create* syscall_mutex_create = (t_syscall_mutex_create*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: MUTEX_CREATE", proceso->pid);

        char* nombre = malloc(syscall_mutex_create->nombre_length + 1);
        memcpy(nombre, syscall_mutex_create->nombre, syscall_mutex_create->nombre_length);
        nombre[syscall_mutex_create->nombre_length] = '\0';

        crear_mutex(nombre);
        free(nombre);

        t_ejecutar_proceso ejecutar = { .pid = proceso->pid};
        enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));
        break;
    }

    case OPCODE_SYSCALL_MUTEX_LOCK: {
        t_syscall_mutex_lock* syscall_mutex_lock = (t_syscall_mutex_lock*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: MUTEX_LOCK", proceso->pid);

        char* nombre = malloc(syscall_mutex_lock->nombre_length +1);
        memcpy(nombre, syscall_mutex_lock->nombre, syscall_mutex_lock->nombre_length);
        nombre[syscall_mutex_lock->nombre_length] = '\0';

        mutex_lock(cpu, proceso, nombre);
        free(nombre);
        break;
    }

    case OPCODE_SYSCALL_MUTEX_UNLOCK: {
        t_syscall_mutex_unlock* syscall_mutex_unlock = (t_syscall_mutex_unlock*) payload;
        log_info(logger, "## (%d) - Solicitó syscall: MUTEX_UNLOCK", proceso->pid);

        char* nombre = malloc(syscall_mutex_unlock->nombre_length +1);
        memcpy(nombre, syscall_mutex_unlock->nombre, syscall_mutex_unlock->nombre_length);
        nombre[syscall_mutex_unlock->nombre_length] = '\0';

        mutex_unlock(cpu, proceso, nombre);
        free(nombre);
        break;
    }

    default:
        log_warning(logger, "Syscall todavía no implementada: %d", opcode);
        break;
    }

    free(payload);
}

void mutex_lock(t_cpu* cpu, t_pcb* proceso, char* nombre) {
    pthread_mutex_lock(&mutex_mutexes);
    t_mutex * mutex = buscar_mutex_por_nombre(nombre);

    if (mutex == NULL) {
        pthread_mutex_unlock(&mutex_mutexes);
        log_warning(logger, "## (%d) intento LOCK de un mutex inexistente: %s", proceso->pid, nombre);

        t_ejecutar_proceso ejecutar = { .pid = proceso->pid };
        enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));
        return;
    }

    if (mutex->duenio == NULL) {
        mutex->duenio = proceso;
        pthread_mutex_unlock(&mutex_mutexes);

        t_ejecutar_proceso ejecutar = { .pid = proceso->pid };
        enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));
    } else {
        if (proceso->prioridad_actual < mutex->duenio->prioridad_actual) {
            log_info(logger, "## (%d) Hereda la prioridad de (%d): %d -> %d", mutex->duenio->pid, proceso->pid, mutex->duenio->prioridad_actual, proceso->prioridad_actual);
            mutex->duenio->prioridad_actual = proceso->prioridad_actual;

            if (mutex->duenio->estado == READY) {
                reubicar_en_ready(mutex->duenio);
            }
        }

        cambiar_estado_proceso(proceso, BLOCKED);
        queue_push(mutex->cola_espera, proceso);
        liberar_cpu(cpu);
        pthread_mutex_unlock(&mutex_mutexes);
    }
}

void mutex_unlock(t_cpu* cpu, t_pcb* proceso, char* nombre) {
    pthread_mutex_lock(&mutex_mutexes);
    t_mutex* mutex = buscar_mutex_por_nombre(nombre);

    if (mutex == NULL || mutex->duenio != proceso) {
        pthread_mutex_unlock(&mutex_mutexes);
        log_warning(logger, "## (%d) intento UNLOCK en un mutex que no le pertenece: %s", proceso->pid, nombre);
        t_ejecutar_proceso ejecutar = { .pid = proceso->pid};
        enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));
        return;
    }

    if (proceso->prioridad_actual != proceso->prioridad_inicial) {
        log_info(logger, "## (%d) Devuelve la prioridad heredada: %d -> %d", proceso->pid, proceso->prioridad_actual, proceso->prioridad_inicial);
        proceso->prioridad_actual = proceso->prioridad_inicial;
    }

    if (!queue_is_empty(mutex->cola_espera)) {
        t_pcb* siguiente = queue_pop(mutex->cola_espera);
        mutex->duenio = siguiente;
        pthread_mutex_unlock(&mutex_mutexes);

        cambiar_estado_proceso(siguiente, READY);
        encolar_proceso_en_ready(siguiente);
    } else {
        mutex->duenio = NULL;
        pthread_mutex_unlock(&mutex_mutexes);
    }

    t_ejecutar_proceso ejecutar = { .pid = proceso->pid };
    enviar_mensaje(cpu->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));
}

void intentar_desalojar(t_pcb* proceso) {
    if (strcmp(config_kernel_scheduler.planification_algorithm, "CMN") != 0 || !config_kernel_scheduler.queue_preemption) {
        return;
    }

    pthread_mutex_lock(&mutex_cpus);

    t_cpu* victima = NULL;
    for(int i = 0; i < list_size(cpus); i++) {
        t_cpu* cpu = list_get(cpus, i);

        if (cpu->proceso_ejecutando == NULL) {
            pthread_mutex_unlock(&mutex_cpus);
            return;
        }
        if (victima == NULL || cpu->proceso_ejecutando->prioridad_actual > victima->proceso_ejecutando->prioridad_actual) {
            victima = cpu;
        }
    }

    if (victima != NULL && proceso->prioridad_actual < victima->proceso_ejecutando->prioridad_actual) {
        t_interrupcion mensaje = { .tipo = INTERRUPT_PREEMPTION };
        enviar_mensaje(victima->socket, OPCODE_INTERRUPT, &mensaje, sizeof(mensaje));
    }

    pthread_mutex_unlock(&mutex_cpus);
}

t_pedido_io* sacar_pedido_io_por_tipo(char* tipo) {
    for (int i = 0; i < list_size(cola_espera_io); i++) {
        t_pedido_io* pedido = list_get(cola_espera_io, i);
        if (strcmp(pedido->tipo, tipo) == 0) {
            list_remove(cola_espera_io, i);
            return pedido;
        }
    }
    return NULL;
}

void gestionar_pedido_io(char* tipo, t_pcb* proceso, uint32_t opcode, void* payload, uint32_t size, uint32_t direccion_stdin) {
    t_io* io = buscar_io_libre(tipo, proceso);

    if (io != NULL) {
        io->direccion_stdin = direccion_stdin;
        enviar_mensaje(io->socket, opcode, payload, size);
    } else {
        t_pedido_io* pedido = malloc(sizeof(t_pedido_io));
        pedido->proceso = proceso;
        strcpy(pedido->tipo, tipo);
        pedido->opcode = opcode;
        pedido->payload = malloc(size);
        memcpy(pedido->payload, payload, size);
        pedido->payload_size = size;
        pedido->direccion_stdin = direccion_stdin;

        pthread_mutex_lock(&mutex_cola_espera_io);
        list_add(cola_espera_io, pedido);
        pthread_mutex_unlock(&mutex_cola_espera_io);
    }
}

void ejecutar_compactacion(t_cpu* cpu_solicitante, t_pcb* proceso, t_crear_segmento segmento) {
    log_info(logger, "## Iniciando compactacion");
    pthread_mutex_lock(&mutex_planificacion);

    int desalojadas = 0;
    pthread_mutex_lock(&mutex_cpus);
    for (int i = 0; i < list_size(cpus); i++) {
        t_cpu* cpu = list_get(cpus, i);
        if (cpu != cpu_solicitante && cpu->proceso_ejecutando != NULL) {
            t_interrupcion mensaje = { .tipo = INTERRUPT_COMPACTATION };
            enviar_mensaje(cpu->socket, OPCODE_INTERRUPT, &mensaje, sizeof(mensaje));
            desalojadas++;
        }
    }
    pthread_mutex_unlock(&mutex_cpus);

    for (int i = 0; i < desalojadas; i++) {
        sem_wait(&sem_cpus_desalojadas);
    }

    pthread_mutex_lock(&mutex_kernel_memory);
    enviar_mensaje(conexion_kernel_memory, OPCODE_COMPACT_ACK, NULL, 0);
    pthread_mutex_unlock(&mutex_kernel_memory);

    sem_wait(&sem_compactacion_finalizada);

    t_respuesta_memoria respuesta = consultar_memoria(OPCODE_CREATE_SEGMENT, &segmento, sizeof(segmento));
    free(respuesta.payload);

    t_ejecutar_proceso ejecutar = { .pid = proceso->pid };
    enviar_mensaje(cpu_solicitante->socket, OPCODE_EXECUTE_PROCESS, &ejecutar, sizeof(ejecutar));

    log_info(logger, "## Fin de compactación");
    pthread_mutex_unlock(&mutex_planificacion);
}

void manejar_notificacion(uint32_t opcode, void* payload) {
    switch (opcode)
    {
    case OPCODE_MEMORY_CORRUPTED:
        log_error(logger, "Memoria corrupta detectada - BSOD");

        finalizar_lista(cola_new);
        finalizar_lista(cola_ready);
        finalizar_lista(cola_exec);
        finalizar_lista(cola_block);
        finalizar_lista(cola_susp_ready);
        finalizar_lista(cola_susp_block);

        if (strcmp(config_kernel_scheduler.planification_algorithm, "CMN") == 0) {
            for (int i = 0; i < config_kernel_scheduler.queues_quantity; i++) {
                finalizar_lista(colas_ready_multinivel[i]);
            }
        }

        exit(EXIT_FAILURE);
        break;
    case OPCODE_NEW_MS_AVAILABLE: 
        log_info(logger, "Nuevo Memory Stick disponible");
        dessuspender_proceso();
        break;
    case OPCODE_COMPACT_FINISHED:
        sem_post(&sem_compactacion_finalizada);
        log_info(logger, "## Fin de compactación");
        break;
    default:
        break;
    }
}

bool es_notificacion(uint32_t opcode) {
    return opcode == OPCODE_MEMORY_CORRUPTED || opcode == OPCODE_NEW_MS_AVAILABLE || opcode == OPCODE_COMPACT_FINISHED;
}

t_respuesta_memoria consultar_memoria(uint32_t opcode, void* payload, uint32_t size) {
    t_respuesta_memoria respuesta = {
        .opcode = 0,
        .payload = NULL,
        .tamanio = 0
    };

    pthread_mutex_lock(&mutex_kernel_memory);

    if (!enviar_mensaje(conexion_kernel_memory, opcode, payload, size)) {
        log_error(logger, "No se pudo enviar el opcode 0x%04X a Kernel Memory", opcode);
        pthread_mutex_unlock(&mutex_kernel_memory);
        return respuesta;
    }

    sem_wait(&sem_respuesta_memoria);
    respuesta = respuesta_memoria;
    pthread_mutex_unlock(&mutex_kernel_memory);
    return respuesta;
}
