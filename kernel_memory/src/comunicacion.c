#include "comunicacion.h"
#include "operaciones.h"

int kernel_scheduler_conexion_fd;
int swap_conexion_fd;

void* atender_hilo_kernel_scheduler(void* arg){
    int kernel_scheduler_fd = inicializarPuerto(config_kernel_memory.puerto_kernel_scheduler);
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

        case CREAR_PROCESO: { //necesitamos: PID + path del archivo de instrucciones
            atender_creacion_proceso(socket);
            break;
        }

        case CREAR_SEGMENTO: { //necesitamos: PID + ID del segmento + tamaño
            atender_creacion_segmento(socket);
            break;
        }

        case ELIMINAR_SEGMENTO: { //necesitamos: PID + ID del segmento a eliminar
            atender_eliminacion_segmento(socket);
            break;
        }

        case CPU_DESALOJADAS: {
            op_code respuesta;

            if (compactar_memoria()) {
                respuesta = COMPACTACION_FINALIZADA;
                send(socket,&respuesta,sizeof(op_code),0);
            } else {
                log_error(logger,"No se pudo completar la compactación");
            }

            break;
        }

        case LEER_DATOS:{ //necesitamos: PID + dirección lógica + tamaño
            atender_lectura_datos(socket);
        }

        case ESCRIBIR_DATOS: { //necesitamos: PID + dirección lógica + tamaño + bytes
            atender_escrituta_datos(socket);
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
    int socket_memory_stick = *((int*) arg);
    free(arg);
    
    int32_t tamanio_memory_stick;

    int bytes_recibidos = recv(socket_memory_stick, &tamanio_memory_stick, sizeof(int32_t), MSG_WAITALL);

    if (bytes_recibidos <= 0) {
        log_error(logger, "El Memory Stick se desconectó antes de informar su tamaño");
        close(socket_memory_stick);
        return NULL;
    }

    if (tamanio_memory_stick <= 0) {
        log_error(logger, "El Memory Stick informó un tamaño inválido: %d", tamanio_memory_stick);
        close(socket_memory_stick);
        return NULL;
    }

    registrar_memory_stick(socket_memory_stick, (uint32_t) tamanio_memory_stick);

    log_info(logger, "## Memory Stick de %d bytes Conectada", tamanio_memory_stick);

    /*
     * El hilo queda atento a la desconexion.
     * Si Kernel Memory tambien intercambia mensajes con Memory Stick, 
     * este loop debe procesarlos
     */
    while (1) {
        int32_t cod_op;

        int resultado = recv(socket_memory_stick, &cod_op, sizeof(int32_t), MSG_WAITALL);

        if (resultado <= 0) {
            log_error(logger, "Se desconectó un Memory Stick");
            manejar_desconexion_memory_stick(socket_memory_stick);
            break;
        }

        //procesar operaciones
         switch (cod_op) {
            
            case -1:
                log_error(logger, "La CPU se desconectó inesperadamente.");
                return NULL;

            default:
                log_warning(logger, "Operación desconocida: %d", cod_op);
                break;
        }
    }

    close(socket_memory_stick);
    return NULL;
}

void registrar_memory_stick(int socket, uint32_t tamanio) {
    t_memory_stick* memory_stick = malloc(sizeof(t_memory_stick));

    if (memory_stick == NULL) {
        log_error(logger, "No se pudo reservar memoria para registrar el Memory Stick");
        return;
    }

    memory_stick->socket = socket;
    memory_stick->tamanio = tamanio;

    pthread_mutex_init(&memory_stick->mutex_socket,NULL);

    pthread_mutex_lock(&mutex_memory_sticks);

    memory_stick->base_global = tamanio_memoria_total;

    list_add(memory_sticks, memory_stick);
    
    tamanio_memoria_total += tamanio;

    pthread_mutex_unlock(&mutex_memory_sticks);

    agregar_hueco_libre(memory_stick->base_global, memory_stick->tamanio);

    notificar_memoria_disponible_al_scheduler();
}

void agregar_hueco_libre(uint32_t base, uint32_t tamanio) {
    pthread_mutex_lock(&mutex_huecos);

    int cantidad_huecos = list_size(huecos_libres);

    if (cantidad_huecos > 0) {
        t_hueco* ultimo_hueco = list_get(huecos_libres, cantidad_huecos - 1);

        uint32_t fin_ultimo_hueco = ultimo_hueco->base + ultimo_hueco->tamanio;

        if (fin_ultimo_hueco == base) {
            ultimo_hueco->tamanio += tamanio;

            pthread_mutex_unlock(&mutex_huecos);
            return;
        }
    }

    t_hueco* nuevo_hueco = malloc(sizeof(t_hueco));

    if (nuevo_hueco == NULL) {
        log_error(logger, "No se pudo crear el nuevo hueco libre");

        pthread_mutex_unlock(&mutex_huecos);
        return;
    }

    nuevo_hueco->base = base;
    nuevo_hueco->tamanio = tamanio;

    list_add(huecos_libres, nuevo_hueco);

    pthread_mutex_unlock(&mutex_huecos);
}

void manejar_desconexion_memory_stick(int socket) {

    log_error(logger, "Memory Stick desconectado: la memoria se considera corrupta");

    notificar_memoria_corrupta_al_scheduler();
}

bool enviar_codigo_al_scheduler(int32_t codigo) {
    pthread_mutex_lock(&mutex_scheduler);

    if (socket_kernel_scheduler < 0) {
        log_error(logger, "No se pudo avisar al Kernel Scheduler");

        pthread_mutex_unlock(&mutex_scheduler);
        return false;
    }

    ssize_t bytes_enviados = send(socket_kernel_scheduler, &codigo, sizeof(int32_t), 0);

    pthread_mutex_unlock(&mutex_scheduler);

    if (bytes_enviados != sizeof(int32_t)) {
        log_error(logger,"No se pudo enviar correctamente el aviso al Kernel Scheduler");

        return false;
    }

    return true;
}

void notificar_memoria_disponible_al_scheduler() {
    int32_t codigo = MEMORIA_DISPONIBLE;

    if (enviar_codigo_al_scheduler(codigo)) {
        log_info(logger, "Se notificó al Kernel Scheduler que hay más memoria disponible");
    }
}

void notificar_memoria_corrupta_al_scheduler() {
    int32_t codigo = MEMORIA_CORRUPTA;

    if (enviar_codigo_al_scheduler(codigo)) {
        log_info(logger, "Se notificó corrupción de memoria al Kernel Scheduler");
    }
}
