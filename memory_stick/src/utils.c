#include "utils.h"
#include "utils/socket.h"
#include <utils/herramientas.h>

t_config_memory_stick cargar_configuracion (t_config* config){
    t_config_memory_stick config_memory_stick;

    config_memory_stick.ip_kernel_memory = config_get_string_value(config,"IP_KERNEL_MEMORY");
    config_memory_stick.puerto_kernel_memory = config_get_string_value(config,"PUERTO_KERNEL_MEMORY");
    config_memory_stick.puerto_escucha = config_get_string_value(config, "PUERTO");
    config_memory_stick.memory_delay =  config_get_int_value(config, "MEMORY_DELAY");
    config_memory_stick.log_level = config_get_string_value(config,"LOG_LEVEL");
    
    return config_memory_stick;
}

void atender_cliente_cpu(t_hilo_cpu_args* args) {
    int socket = args->socket_cliente;
    int id = args->id_cpu;
    t_log* logger = args->logger;
    void* memoria_principal = args->memoria_principal;
    int tamano_memoria = args->tamano_memoria;
    int memory_delay = args->config->memory_delay;
    pthread_mutex_t* mutex_memoria = args->mutex_memoria;

    log_info(logger, "Atendiendo CPU #%d", id);

    while (1) {
        int cod_op = recibir_operacion(socket);

        if (cod_op == -1) {
            log_error(logger, "La CPU #%d se ha desconectado.", id);
            break; 
        }

        switch (cod_op) {
            case LEER_MEMORIA: {
                int32_t pid;
                int32_t direccion_fisica;
                int32_t tamanio;
                int32_t respuesta;

                recv(socket, &pid, sizeof(int32_t), MSG_WAITALL);
                recv(socket, &direccion_fisica, sizeof(int32_t), MSG_WAITALL);
                recv(socket, &tamanio, sizeof(int32_t), MSG_WAITALL);

                log_info(logger, "## PID: %d - LEER - Dir. Fisica: %d - Tamano: %d", pid, direccion_fisica, tamanio);
                usleep(memory_delay * 1000);

                if (direccion_fisica < 0 || tamanio <= 0 || direccion_fisica > tamano_memoria - tamanio) {
                    respuesta = -1;
                    send(socket, &respuesta, sizeof(int32_t), 0);
                    log_error(logger, "Lectura fuera de rango. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    break;
                }

                respuesta = 0;
                send(socket, &respuesta, sizeof(int32_t), 0);

                void* buffer_lectura = malloc(tamanio);
                validar_recurso(buffer_lectura, "Buffer lectura", "malloc");

                pthread_mutex_lock(mutex_memoria);
                memcpy(buffer_lectura, (char*)memoria_principal + direccion_fisica, tamanio);
                pthread_mutex_unlock(mutex_memoria);

                send(socket, buffer_lectura, tamanio, 0);
                log_info(logger, "## Lectura de %d bytes", tamanio);
                free(buffer_lectura);
                break;
            }

            case ESCRIBIR_MEMORIA: {
                int32_t pid;
                int32_t direccion_fisica;
                int32_t tamanio;
                int32_t respuesta;

                recv(socket, &pid, sizeof(int32_t), MSG_WAITALL);
                recv(socket, &direccion_fisica, sizeof(int32_t), MSG_WAITALL);
                recv(socket, &tamanio, sizeof(int32_t), MSG_WAITALL);

                if (direccion_fisica < 0 || tamanio <= 0) {
                    respuesta = -1;
                    send(socket, &respuesta, sizeof(int32_t), 0);
                    log_error(logger, "Escritura invalida. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    break;
                }

                void* buffer_escritura = malloc(tamanio);
                validar_recurso(buffer_escritura, "Buffer escritura", "malloc");
                recv(socket, buffer_escritura, tamanio, MSG_WAITALL);

                log_info(logger, "## PID: %d - ESCRIBIR - Dir. Fisica: %d - Tamano: %d", pid, direccion_fisica, tamanio);
                usleep(memory_delay * 1000);

                if (direccion_fisica > tamano_memoria - tamanio) {
                    respuesta = -1;
                    send(socket, &respuesta, sizeof(int32_t), 0);
                    log_error(logger, "Escritura fuera de rango. Dir. Fisica: %d - Tamano: %d", direccion_fisica, tamanio);
                    free(buffer_escritura);
                    break;
                }

                pthread_mutex_lock(mutex_memoria);
                memcpy((char*)memoria_principal + direccion_fisica, buffer_escritura, tamanio);
                pthread_mutex_unlock(mutex_memoria);

                respuesta = 0;
                send(socket, &respuesta, sizeof(int32_t), 0);
                log_info(logger, "## Escritura de %d bytes", tamanio);
                free(buffer_escritura);
                break;
            }

            default:
                log_warning(logger, "Operacion desconocida de la CPU #%d: %d", id, cod_op);
                break;
        }
        log_info(logger, "Se recibió una petición de la CPU #%d", id);
        
    }

    close(socket);
    free(args);
    log_info(logger, "Finalizando hilo de atención para CPU #%d", id);
}