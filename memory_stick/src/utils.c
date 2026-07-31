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

bool enviar_mensaje_memory_stick(
    int socket,
    uint32_t opcode,
    const void* payload,
    uint32_t payload_size
) {
    if (payload_size > 0 && payload == NULL) {
        return false;
    }

    t_header header = {
        .opcode = opcode,
        .payload_size = payload_size
    };

    return enviar_todo(socket, &header, sizeof(header)) &&
        (payload_size == 0 || enviar_todo(socket, payload, payload_size));
}

void atender_operaciones_memoria(
    int socket,
    const char* id_cpu,
    bool es_kernel_memory,
    t_log* logger,
    void* memoria_principal,
    int tamano_memoria,
    int memory_delay,
    pthread_mutex_t* mutex_memoria
) {
    while (1) {
        t_header header;
        if (!recibir_todo(socket, &header, sizeof(header))) {
            if (es_kernel_memory) {
                log_error(logger, "Kernel Memory se ha desconectado.");
            } else {
                log_error(logger, "La CPU #%s se ha desconectado.", id_cpu);
            }
            break; 
        }

        void* payload = NULL;
        if (header.payload_size > 0) {
            payload = malloc(header.payload_size);
            if (payload == NULL || !recibir_todo(socket, payload, header.payload_size)) {
                free(payload);
                break;
            }
        }

        switch (header.opcode) {

            // cod_op de lectura de datos
            // desde las CPU (OPCODE_MS_READ) y desde KERNEL MEMORY (OPCODE_KM_MS_READ)
            case OPCODE_MS_READ:
            case OPCODE_KM_MS_READ: {
                uint32_t direccion_fisica;
                uint32_t tamanio;

                if (header.payload_size != sizeof(uint32_t) * 2) {
                    uint32_t tamanio_respuesta = 0;
                    uint32_t opcode_respuesta =
                        header.opcode == OPCODE_KM_MS_READ
                        ? OPCODE_KM_MS_READ_RSP
                        : OPCODE_MS_READ_RSP;

                    enviar_mensaje_memory_stick(
                        socket,
                        opcode_respuesta,
                        &tamanio_respuesta,
                        sizeof(tamanio_respuesta)
                    );
                    log_error(logger, "Payload de lectura invalido");
                    break;
                }

                memcpy(&direccion_fisica, payload, sizeof(direccion_fisica));
                memcpy(
                    &tamanio,
                    (uint8_t*)payload + sizeof(direccion_fisica),
                    sizeof(tamanio)
                );

                log_info(logger, "Peticion de lectura - Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                usleep(memory_delay * 1000);

                if (tamanio == 0 || tamanio > (uint32_t)tamano_memoria || direccion_fisica > (uint32_t)tamano_memoria - tamanio) {
                    uint32_t opcode_respuesta =
                        header.opcode == OPCODE_KM_MS_READ
                        ? OPCODE_KM_MS_READ_RSP
                        : OPCODE_MS_READ_RSP;
                    uint32_t tamanio_respuesta = 0;

                    enviar_mensaje_memory_stick(
                        socket,
                        opcode_respuesta,
                        &tamanio_respuesta,
                        sizeof(tamanio_respuesta)
                    );
                    log_error(logger, "Lectura fuera de rango. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    break;
                }

                bool es_lectura_kernel_memory =
                    header.opcode == OPCODE_KM_MS_READ;
                uint32_t offset_datos =
                    es_lectura_kernel_memory ? sizeof(uint32_t) : 0;
                uint32_t payload_respuesta = offset_datos + tamanio;
                void* buffer_lectura = malloc(payload_respuesta);
                validar_recurso(buffer_lectura, "Buffer lectura", "malloc");

                if (es_lectura_kernel_memory) {
                    memcpy(buffer_lectura, &tamanio, sizeof(tamanio));
                }

                pthread_mutex_lock(mutex_memoria);
                memcpy(
                    (uint8_t*)buffer_lectura + offset_datos,
                    (uint8_t*)memoria_principal + direccion_fisica,
                    tamanio
                );
                pthread_mutex_unlock(mutex_memoria);

                uint32_t opcode_respuesta =
                    header.opcode == OPCODE_KM_MS_READ
                    ? OPCODE_KM_MS_READ_RSP
                    : OPCODE_MS_READ_RSP;
                enviar_mensaje_memory_stick(
                    socket,
                    opcode_respuesta,
                    buffer_lectura,
                    payload_respuesta
                );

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

                if (header.payload_size < sizeof(uint32_t) * 2) {
                    enviar_mensaje_memory_stick(socket, OPCODE_ACK, NULL, 0);
                    log_error(logger, "Payload de escritura invalido");
                    break;
                }

                memcpy(&direccion_fisica, payload, sizeof(direccion_fisica));
                memcpy(
                    &tamanio,
                    (uint8_t*)payload + sizeof(direccion_fisica),
                    sizeof(tamanio)
                );

                if (tamanio != header.payload_size - sizeof(uint32_t) * 2 ||
                    tamanio == 0 ||
                    tamanio > (uint32_t)tamano_memoria) {
                    enviar_mensaje_memory_stick(socket, OPCODE_ACK, NULL, 0);
                    log_error(logger, "Escritura invalida. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    break;
                }

                log_info(logger, "Peticion de escritura - Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                usleep(memory_delay * 1000);

                if (direccion_fisica > (uint32_t)tamano_memoria - tamanio) {
                    enviar_mensaje_memory_stick(socket, OPCODE_ACK, NULL, 0);
                    log_error(logger, "Escritura fuera de rango. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    break;
                }

                pthread_mutex_lock(mutex_memoria);
                memcpy(
                    (uint8_t*)memoria_principal + direccion_fisica,
                    (uint8_t*)payload + sizeof(uint32_t) * 2,
                    tamanio
                );
                pthread_mutex_unlock(mutex_memoria);

                enviar_mensaje_memory_stick(socket, OPCODE_ACK, NULL, 0);

                log_info(logger, "## Escritura de %d bytes", tamanio);
                break;
            }

            default:
                if (es_kernel_memory) {
                    log_error(logger, "Operacion desconocida de Kernel Memory: %u", header.opcode);
                } else {
                    log_error(logger, "Operacion desconocida de la CPU #%s: %u", id_cpu, header.opcode);
                }
                break;
        }

        free(payload);
    }
}

void* atender_cliente_cpu(void* arg) {
    t_hilo_cpu_args* args = arg;
    t_log* logger = args->logger;
    t_header handshake;

    if (!recibir_todo(args->socket_cliente, &handshake, sizeof(handshake))) {
        log_error(logger, "No se pudo recibir el handshake de CPU");
        close(args->socket_cliente);
        free(args);
        return NULL;
    }

    if (handshake.opcode != OPCODE_HANDSHAKE_CPU_KM ||
        handshake.payload_size != MAX_CPU_ID_LEN) {

        log_error(logger,
            "Handshake invalido de CPU. Opcode: %u - Payload size: %u",
            handshake.opcode,
            handshake.payload_size);
        close(args->socket_cliente);
        free(args);
        return NULL;
    }

    if (!recibir_todo(args->socket_cliente, args->id_cpu, MAX_CPU_ID_LEN)) {
        log_error(logger, "No se pudo recibir el identificador de CPU");
        close(args->socket_cliente);
        free(args);
        return NULL;
    }
    args->id_cpu[MAX_CPU_ID_LEN] = '\0';

    if (!enviar_mensaje_memory_stick(args->socket_cliente, OPCODE_ACK, NULL, 0)) {
        log_error(logger, "No se pudo confirmar el handshake de CPU #%s", args->id_cpu);
        close(args->socket_cliente);
        free(args);
        return NULL;
    }

    log_info(args->logger, "Atendiendo CPU #%s", args->id_cpu);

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
    char id_cpu[MAX_CPU_ID_LEN + 1];
    memcpy(id_cpu, args->id_cpu, sizeof(id_cpu));
    free(args);
    log_info(logger, "Finalizando hilo de atencion para CPU #%s", id_cpu);
    return NULL;
}

void* atender_kernel_memory(void* arg) {
    t_hilo_kernel_memory_args* args = arg;
    t_log* logger = args->logger;

    log_info(args->logger, "Atendiendo Kernel Memory");

    atender_operaciones_memoria(
        args->socket_kernel_memory,
        NULL,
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
    return NULL;
}
