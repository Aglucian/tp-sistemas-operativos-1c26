#include "utils.h"

t_config_memory_stick cargar_configuracion(t_config* config){
    t_config_memory_stick config_memory_stick;

    config_memory_stick.ip_kernel_memory = config_get_string_value(config,"IP_KERNEL_MEMORY");
    config_memory_stick.puerto_kernel_memory = config_get_string_value(config,"PUERTO_KERNEL_MEMORY");
    config_memory_stick.puerto_escucha = config_get_string_value(config, "PUERTO");
    config_memory_stick.memory_delay =  config_get_int_value(config, "MEMORY_DELAY");
    config_memory_stick.log_level = config_get_string_value(config,"LOG_LEVEL");
    
    return config_memory_stick;
}

static void atender_operaciones_memoria(
    int socket,
    int id_cpu,
    bool es_kernel_memory,
    t_log* logger,
    void* memoria_principal,
    int tamano_memoria,
    int memory_delay,
    pthread_mutex_t* mutex_memoria
) {
    while (1) {
        int cod_op = recibir_operacion(socket);

        if (cod_op == -1) {
            if (es_kernel_memory) {
                log_error(logger, "Kernel Memory se ha desconectado.");
            } else {
                log_error(logger, "La CPU #%d se ha desconectado.", id_cpu);
            }
            break; 
        }

        uint32_t payload_size;
        recv(socket, &payload_size, sizeof(uint32_t), MSG_WAITALL);

        switch (cod_op) {

            // cod_op de lectura de datos
            // desde las CPU (OPCODE_MS_READ) y desde KERNEL MEMORY (OPCODE_KM_MS_READ)
            case OPCODE_MS_READ:
            case OPCODE_KM_MS_READ: {
                uint32_t direccion_fisica;
                uint32_t tamanio;

                recv(socket, &direccion_fisica, sizeof(uint32_t), MSG_WAITALL);
                recv(socket, &tamanio, sizeof(uint32_t), MSG_WAITALL);

                log_info(logger, "Peticion de lectura - Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                usleep(memory_delay * 1000);

                if (payload_size != sizeof(uint32_t) * 2 || tamanio == 0 || tamanio > (uint32_t)tamano_memoria || direccion_fisica > (uint32_t)tamano_memoria - tamanio) {
                    uint32_t opcode_respuesta = cod_op == OPCODE_KM_MS_READ ? OPCODE_KM_MS_READ_RSP : OPCODE_MS_READ_RSP;
                    uint32_t payload_respuesta = sizeof(uint32_t);
                    uint32_t tamanio_respuesta = 0;

                    send(socket, &opcode_respuesta, sizeof(uint32_t), 0);
                    send(socket, &payload_respuesta, sizeof(uint32_t), 0);
                    send(socket, &tamanio_respuesta, sizeof(uint32_t), 0);
                    log_error(logger, "Lectura fuera de rango. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    break;
                }

                void* buffer_lectura = malloc(tamanio);
                validar_recurso(buffer_lectura, "Buffer lectura", "malloc");

                pthread_mutex_lock(mutex_memoria);
                memcpy(buffer_lectura, (char*)memoria_principal + direccion_fisica, tamanio);
                pthread_mutex_unlock(mutex_memoria);

                uint32_t opcode_respuesta = cod_op == OPCODE_KM_MS_READ ? OPCODE_KM_MS_READ_RSP : OPCODE_MS_READ_RSP;
                uint32_t payload_respuesta = sizeof(uint32_t) + tamanio;

                send(socket, &opcode_respuesta, sizeof(uint32_t), 0);
                send(socket, &payload_respuesta, sizeof(uint32_t), 0);
                send(socket, &tamanio, sizeof(uint32_t), 0);
                send(socket, buffer_lectura, tamanio, 0);

                log_info(logger, "## Lectura de %d bytes", tamanio);
                free(buffer_lectura);
                break;
            }

            // cod_op de escritura de datos
            // desde las CPU (OPCODE_MS_WRITE) y desde KERNEL MEMORY (OPCODE_KM_MS_WRITE)
            case OPCODE_MS_WRITE:
            case OPCODE_KM_MS_WRITE: {
                uint32_t direccion_fisica;
                uint32_t tamanio;

                recv(socket, &direccion_fisica, sizeof(uint32_t), MSG_WAITALL);
                recv(socket, &tamanio, sizeof(uint32_t), MSG_WAITALL);

                if (payload_size != sizeof(uint32_t) * 2 + tamanio || tamanio == 0 || tamanio > (uint32_t)tamano_memoria) {
                    uint32_t opcode_respuesta = OPCODE_ACK;
                    uint32_t payload_respuesta = 0;

                    send(socket, &opcode_respuesta, sizeof(uint32_t), 0);
                    send(socket, &payload_respuesta, sizeof(uint32_t), 0);
                    log_error(logger, "Escritura invalida. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    break;
                }

                void* buffer_escritura = malloc(tamanio);
                validar_recurso(buffer_escritura, "Buffer escritura", "malloc");
                recv(socket, buffer_escritura, tamanio, MSG_WAITALL);

                log_info(logger, "Peticion de escritura - Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                usleep(memory_delay * 1000);

                if (direccion_fisica > (uint32_t)tamano_memoria - tamanio) {
                    uint32_t opcode_respuesta = OPCODE_ACK;
                    uint32_t payload_respuesta = 0;

                    send(socket, &opcode_respuesta, sizeof(uint32_t), 0);
                    send(socket, &payload_respuesta, sizeof(uint32_t), 0);
                    log_error(logger, "Escritura fuera de rango. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    free(buffer_escritura);
                    break;
                }

                pthread_mutex_lock(mutex_memoria);
                memcpy((char*)memoria_principal + direccion_fisica, buffer_escritura, tamanio);
                pthread_mutex_unlock(mutex_memoria);

                uint32_t opcode_respuesta = OPCODE_ACK;
                uint32_t payload_respuesta = 0;

                send(socket, &opcode_respuesta, sizeof(uint32_t), 0);
                send(socket, &payload_respuesta, sizeof(uint32_t), 0);

                log_info(logger, "## Escritura de %d bytes", tamanio);
                free(buffer_escritura);
                break;
            }

            default:
                if (es_kernel_memory) {
                    log_warning(logger, "Operacion desconocida de Kernel Memory: %d", cod_op);
                } else {
                    log_warning(logger, "Operacion desconocida de la CPU #%d: %d", id_cpu, cod_op);
                }
                break;
        }
        
    }
}

void atender_cliente_cpu(t_hilo_cpu_args* args) {
    t_log* logger = args->logger;
    int id_cpu = args->id_cpu;

    log_info(args->logger, "Atendiendo CPU #%d", args->id_cpu);

    atender_operaciones_memoria(
        args->socket_cliente,
        args->id_cpu,
        false,
        args->logger,
        args->memoria_principal,
        args->tamano_memoria,
        args->config->memory_delay,
        args->mutex_memoria
    );

    close(args->socket_cliente);
    free(args);
    log_info(logger, "Finalizando hilo de atencion para CPU #%d", id_cpu);
}

void atender_kernel_memory(t_hilo_kernel_memory_args* args) {
    t_log* logger = args->logger;

    log_info(args->logger, "Atendiendo Kernel Memory");

    atender_operaciones_memoria(
        args->socket_kernel_memory,
        -1,
        true,
        args->logger,
        args->memoria_principal,
        args->tamano_memoria,
        args->config->memory_delay,
        args->mutex_memoria
    );

    close(args->socket_kernel_memory);
    free(args);
    log_info(logger, "Finalizando hilo de atencion para Kernel Memory");
}
