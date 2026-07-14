#include "comunicacion.h"
#include "operaciones.h"

int kernel_scheduler_conexion_fd;
int swap_conexion_fd;

void* atender_hilo_kernel_scheduler(void* arg){
    int kernel_scheduler_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_KERNEL_SCHEDULER"));
    if (kernel_scheduler_fd) log_info(logger, "Escuchando Kernel Scheduler");
    
    kernel_scheduler_conexion_fd = escucharPuerto(kernel_scheduler_fd);
    
    // Valido que se haya conectado
    if (kernel_scheduler_conexion_fd != -1){ // Se conecta bien
        log_info(logger, "Conectado con Kernel Scheduler");
        
        while(1) {
            // Esperamos operacion de scheduler
            int cod_op = recibir_operacion(kernel_scheduler_conexion_fd);
            
            // Verifico que sea válido el cod_op
            if (cod_op == -1) {
                log_error(logger, "El KERNEL SCHEDULER se ha desconectado");
                break;
            }
            
            // Proceso cod_op
            atender_peticion_kernel_scheduler(cod_op, kernel_scheduler_conexion_fd, logger);
        }
    } else { // Si falla la conexion
        log_error(logger, "ERROR no se pudo conectar con kernel scheduler");
    }
    
    return NULL;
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

void* atender_hilo_swap(void* arg){
    int swap_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_SWAP"));
    if (swap_fd) log_info(logger, "Escuchando Swap");
    
    swap_conexion_fd = escucharPuerto(swap_fd);
    if (swap_conexion_fd){
        log_info(logger, "Conectado con Swap");
        while(1) {
            // Esperamos operacion de Swap
            int cod_op = recibir_operacion(swap_conexion_fd);
            
            // Verifico que sea válido el cod_op
            if (cod_op == -1) {
                log_error(logger, "El modulo SWAP se ha desconectado");
                break;
            }
            
            // Proceso cod_op
            atender_peticion_kernel_scheduler(cod_op, kernel_scheduler_conexion_fd, logger);
        }
    }else{
        log_error(logger, "ERROR no se pudo conectar con swap");
    }
    return NULL;
}
void* atender_cliente_cpu(void* arg) {
    int socket_cpu = *(int*)arg;
    
    free(arg); 

    while (1) {
       
        int cod_op = recibir_operacion(socket_cpu);

        if (cod_op == -1) {
            log_error(logger, "La CPU conectada al socket %d se ha desconectado", socket_cpu);
            break;
        }
        atender_peticion_cpu(cod_op, socket_cpu, logger);
    }

    return NULL;
}

void atender_peticion_cpu(int cod_op, int socket_actual, t_log* logger) {
    switch (cod_op) {
        case OBTENER_INSTRUCCIONES: {
            int32_t pid, pc;
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &pc, sizeof(int32_t), MSG_WAITALL);
            
            // Llamamos a la lógica para que resuelva qué instrucción es
            char* instruccion = obtener_instruccion_por_pc(pid, pc);
                        
            // Enviamos la respuesta (sumamos 1 para el '\0')
            send(socket_actual, instruccion, strlen(instruccion) + 1, 0);
            
            free(instruccion); // Limpiamos la memoria
            break;
        }

        case LEER_MEMORIA: {
            int32_t pid, direccion_logica, tamanio;
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &direccion_logica, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &tamanio, sizeof(int32_t), MSG_WAITALL);
            
            char* datos_leidos = NULL;
            
            // La capa de lógica hace el log y nos devuelve los datos (Mock)
            int32_t r_ok = mock_leer_memoria(pid, direccion_logica, tamanio, &datos_leidos);
            
            send(socket_actual, &r_ok, sizeof(int32_t), 0);
            if (r_ok == 0 && datos_leidos != NULL) { // Asumimos 0 como OK en tu código
                send(socket_actual, datos_leidos, tamanio, 0);
                free(datos_leidos);
            }
            break;
        }

        case ESCRIBIR_MEMORIA: {
            int32_t pid, direccion_logica, tamanio;
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &direccion_logica, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &tamanio, sizeof(int32_t), MSG_WAITALL);
            
            // Limpiamos el socket recibiendo los datos que no vamos a usar por ahora
            char* buffer_descarte = malloc(tamanio);
            recv(socket_actual, buffer_descarte, tamanio, MSG_WAITALL);
            free(buffer_descarte);
            
            // La lógica registra el log y devuelve OK
            int32_t w_ok = mock_escribir_memoria(pid, direccion_logica, tamanio); 
            
            send(socket_actual, &w_ok, sizeof(int32_t), 0);
            break;
        }

        case GUARDAR_CONTEXTO: {
            int32_t pid;
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            
            int32_t registros[4];
            recv(socket_actual, registros, sizeof(registros), MSG_WAITALL);
            
            int32_t respuesta_ok = mock_guardar_contexto(pid, registros);
            send(socket_actual, &respuesta_ok, sizeof(int32_t), 0);
            break;
        }

        case OBTENER_CONTEXTO: {
            int32_t pid;
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            
            int32_t registros_mock[4];
            mock_obtener_contexto(pid, registros_mock);
            
            send(socket_actual, registros_mock, sizeof(registros_mock), 0);
            break;
        }
    }
}

void* atender_cliente_memory_stick(void* arg) {
    int socket_memory_stick_cliente = *((int*) arg);
    int cod_op;
    free(arg);
    while (recv(socket_memory_stick_cliente, &cod_op, sizeof(int), MSG_WAITALL) > 0) {
        
        switch (cod_op) {
            
            case -1:
                log_error(logger, "La CPU se desconectó inesperadamente.");
                return NULL;

            default:
                log_warning(logger, "Operación desconocida: %d", cod_op);
                break;
        }
    }
    log_info(logger, "Memory Stick desconocido");
    close(socket_memory_stick_cliente);
    return NULL;
}
