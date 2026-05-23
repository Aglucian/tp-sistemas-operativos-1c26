#include "utils.h"

t_config_kernel_memory cargar_configuracion_memory(t_config* config) {
    t_config_kernel_memory config_kernel_memory;

    config_kernel_memory.log_level = config_get_string_value(config, "LOG_LEVEL");
    config_kernel_memory.allocation_strategy = config_get_string_value(config, "ALLOCATION_STRATEGY");
    config_kernel_memory.scripts_basepath = config_get_string_value(config, "SCRIPTS_BASEPATH");
    config_kernel_memory.ip = config_get_string_value(config, "IP");
    config_kernel_memory.puerto_cpu = config_get_string_value(config, "PUERTO_CPU");
    config_kernel_memory.puerto_kernel_scheduler = config_get_string_value(config, "PUERTO_KERNEL_SCHEDULER");
    config_kernel_memory.puerto_memory_stick = config_get_string_value(config, "PUERTO_MEMORY_STICK");
    config_kernel_memory.puerto_swap = config_get_string_value(config, "PUERTO_SWAP");
    config_kernel_memory.segment_max_size = config_get_int_value(config, "SEGMENT_MAX_SIZE");
    config_kernel_memory.instruction_delay = config_get_int_value(config, "INSTRUCTION_DELAY");
    config_kernel_memory.compaction_delay = config_get_int_value(config, "COMPACTION_DELAY");

    return config_kernel_memory;
}

void atender_peticion_cpu(int cod_op, int socket_actual, t_log* logger) {
    switch (cod_op) {
        case OBTENER_INSTRUCCIONES: {
            log_info(logger, "Petición: Obtener lista de instrucciones.");
            
            // recibir PID y PC de la CPU 
            int32_t pid, pc;
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &pc, sizeof(int32_t), MSG_WAITALL);
            
            log_info(logger, "## PID: %d - Obtener instrucción - PC: %d", pid, pc);
            
            // buscar instrucción dummy segun el Program Counter
            char instruccion[64];
            if (pc == 0) {
                strcpy(instruccion, "SET AX 10");
            } else if (pc == 1) {
                strcpy(instruccion, "SUM AX BX");
            } else {
                strcpy(instruccion, "EXIT");
            }
            
			log_info(logger, "## PID: %d - Obtener instrucción: %d - Instrucción: %s", pid, pc, instruccion);

            // enviar respuesta serializada de tamaño fijo
            send(socket_actual, instruccion, strlen(instruccion) + 1, 0);
            break;
        }

        case LEER_MEMORIA: {
            log_info(logger, "Petición: Leer memoria.");
            int32_t pid, direccion_logica, tamanio;
            int32_t dir_fisica_mock = 0;
            int32_t r_ok = 0;
            // deserializamos los datos que envía la CPU
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &direccion_logica, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &tamanio, sizeof(int32_t), MSG_WAITALL);
            
            log_info(logger, "## PID: %d - LEER - Dir. Física: %d - Tamaño: %d", pid, dir_fisica_mock, tamanio);
            
            // enviamos el código OK (0) 
            send(socket_actual, &r_ok, sizeof(int32_t), 0);
            
            char* datos_mock = malloc(tamanio);
            memset(datos_mock, 'A', tamanio);
            send(socket_actual, datos_mock, tamanio, 0);
            free(datos_mock);
            break;
        }

        case ESCRIBIR_MEMORIA: {
            log_info(logger, "Petición: Escribir memoria.");
            int32_t pid, direccion_logica, tamanio;
            
            // deserializamos 
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &direccion_logica, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &tamanio, sizeof(int32_t), MSG_WAITALL);
            
            // recibimos los bytes que la CPU queria escribir para limpiar el socket y los descartamos
            char* buffer_descarte = malloc(tamanio);
            recv(socket_actual, buffer_descarte, tamanio, MSG_WAITALL);
            free(buffer_descarte);
            
            
			log_info(logger, "## PID: %d - ESCRIBIR - Dir. Física: %d - Tamaño: %d", pid, dir_fisica_mock, tamanio);

            int32_t w_ok = 0; 
            send(socket_actual, &w_ok, sizeof(int32_t), 0);
            break;
        }

		case GUARDAR_CONTEXTO: {
			int32_t pid;
			recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
			
			// simulamos recibir los registros de la CPU (por ejemplo 4 enteros dummy que representen AX, BX, CX, DX)
			int32_t registros[4];
			recv(socket_actual, registros, sizeof(registros), MSG_WAITALL);
			
			log_info(logger, "## Contexto Guardado para PID: %d (Mock)", pid);
			
			int32_t respuesta_ok = 0;
			send(socket_actual, &respuesta_ok, sizeof(int32_t), 0);
			break;
		}

		case OBTENER_CONTEXTO: {
			int32_t pid;
			recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
			
			log_info(logger, "## Contexto Solicitado para PID: %d (Mock)", pid);
			
			int32_t registros_mock[4] = {1, 2, 3, 4};
			send(socket_actual, registros_mock, sizeof(registros_mock), 0);
			break;
		}
    }
}

void atender_peticion_kernel_scheduler(int cod_op, int socket, t_log* logger) {
     switch (cod_op) {
        case OBTENER_ESPACIO_LIBRE: {
            int32_t espacio = 4096;
            send(socket, &espacio, sizeof(int32_t), 0);
            break;
        }

        case CREAR_PROCESO: {
            int32_t pid;
            recv(socket, &pid, sizeof(int32_t), MSG_WAITALL);

            // despues vamos a guardar path también
            log_info(logger, "## PID: %d - Proceso Creado", pid);

            int32_t ok = 0;
            send(socket, &ok, sizeof(int32_t), 0);
            break;
        }

        default:
            log_warning(logger, "Kernel Scheduler envió una operación desconocida");
            break;
    }
}

