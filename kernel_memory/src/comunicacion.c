#include "comunicacion.h"
#include "operaciones.h"

#define MAX_PAYLOAD_SIZE (64U * 1024U * 1024U)

int kernel_scheduler_conexion_fd;

void* atender_hilo_kernel_scheduler(void* arg){
    int kernel_scheduler_fd = inicializarPuerto(config_kernel_memory.puerto_kernel_scheduler);
    if (kernel_scheduler_fd) log_info(logger, "Escuchando Kernel Scheduler");
    
    kernel_scheduler_conexion_fd = escucharPuerto(kernel_scheduler_fd);
    
    // Valido que se haya conectado
    if (kernel_scheduler_conexion_fd != -1){ // Se conecta bien
        log_info(logger, "Conectado con Kernel Scheduler");
        
        while(1) {
            t_header header;
            void* payload = NULL;

            if (!recibir_todo(kernel_scheduler_conexion_fd, &header, sizeof(header))) {
                log_error(logger, "El KERNEL SCHEDULER se ha desconectado");
                break;
            }

            if (header.payload_size > MAX_PAYLOAD_SIZE) {
                log_error(logger,
                    "Payload demasiado grande enviado por Kernel Scheduler: %u bytes",
                    header.payload_size);
                break;
            }

            if (header.payload_size > 0) {
                payload = malloc(header.payload_size);

                if (payload == NULL) {
                    log_error(logger,
                        "No se pudo reservar memoria para el payload de Kernel Scheduler");
                    break;
                }

                if (!recibir_todo(kernel_scheduler_conexion_fd, payload, header.payload_size)) {
                    log_error(logger,
                        "No se pudo recibir el payload completo de Kernel Scheduler");
                    free(payload);
                    break;
                }
            }

            atender_peticion_kernel_scheduler(
                header.opcode,
                payload,
                header.payload_size,
                kernel_scheduler_conexion_fd,
                logger);

            free(payload);
        }
    } else { // Si falla la conexion
        log_error(logger, "ERROR no se pudo conectar con kernel scheduler");
    }
    
    return NULL;
}

void atender_peticion_kernel_scheduler(uint32_t cod_op, const void* payload, uint32_t payload_size, int socket, t_log* logger) {
     
    switch (cod_op) {

        case OPCODE_CREATE_PROCESS: { //necesitamos: PID + path del archivo de instrucciones
            atender_creacion_proceso(payload, payload_size, socket);
            break;
        }

        case OPCODE_CREATE_SEGMENT: { //necesitamos: PID + ID del segmento + tamaño
            atender_creacion_segmento(payload, payload_size, socket);
            break;
        }

        case OPCODE_DELETE_SEGMENT: { //necesitamos: PID + ID del segmento a eliminar
            atender_eliminacion_segmento(payload, payload_size, socket);
            break;
        }

        case OPCODE_SUSPEND_PROCESS: {
            atender_suspension_proceso(payload, payload_size, socket);
            break;
        }

        case OPCODE_UNSUSPEND_PROCESS: {
            atender_desuspension_proceso(payload, payload_size, socket);
            break;
        }

        case OPCODE_FINISH_PROCESS: {
            atender_finalizacion_proceso(payload, payload_size, socket);
            break;
        }

        case OPCODE_COMPACT_ACK: {
            atender_confirmacion_compactacion(payload, payload_size, socket, logger);
            break;
        }

        case OPCODE_READ_MEMORY:{ //necesitamos: PID + dirección lógica + tamaño
            atender_lectura_datos(payload, payload_size, socket);
            break;
        }

        case OPCODE_WRITE_MEMORY: { //necesitamos: PID + dirección lógica + tamaño + bytes
            atender_escritura_datos(payload, payload_size, socket);
            break;
        }

        default:
            log_error(logger, "Kernel Scheduler envió una operación desconocida: %d", cod_op);
            break;
    }
}

void atender_confirmacion_compactacion(const void* payload, uint32_t payload_size, int socket, t_log* logger) {
    (void) payload;

    if (payload_size != 0) {
        log_error(logger,
            "Tamaño inválido para confirmar compactación: %u",
            payload_size);
        return;
    }

    if (compactar_memoria()) {
        if (!enviar_mensaje(socket, OPCODE_COMPACT_FINISHED, NULL, 0)) {
            log_error(logger, "No se pudo confirmar la finalización de la compactación");
        }
    } else {
        log_error(logger,"No se pudo completar la compactación");
    }
}

void* atender_hilo_swap(void* arg){
    int swap_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_SWAP"));
    if (swap_fd) log_info(logger, "Escuchando Swap");
    
    swap_conexion_fd = escucharPuerto(swap_fd);
    if (swap_conexion_fd){
        log_info(logger, "Conectado con Swap");

        if (!recibir_todo(
                swap_conexion_fd,
                &tamanio_swap_total,
                sizeof(tamanio_swap_total)) ||
            !recibir_todo(
                swap_conexion_fd,
                &tamaño_bloque_swap,
                sizeof(tamaño_bloque_swap))) {
            log_error(logger, "No se pudo recibir la configuración completa de Swap");
            return NULL;
        }

        inicializar_bitmap_swap(tamanio_swap_total, tamaño_bloque_swap);
        // TODO : FALTARIA AGREGAR QUE PASA CON SWAP - AUNQUE SOLO SE USA PARA SUSPENDER O DES-SUSPENDER PROCESOS
    }else{
        log_error(logger, "ERROR no se pudo conectar con swap");
    }
    return NULL;
}
void* atender_cliente_cpu(void* arg) {
    int socket_cpu = *(int*)arg;
    free(arg);

    bool handshake_completo = false;

    while (1) {
        uint32_t cod_op;
        uint32_t payload_size;
        void* payload;

        if (!recibir_mensaje_cpu(socket_cpu, &cod_op, &payload, &payload_size)) {
            log_error(logger, "La CPU conectada al socket %d se ha desconectado", socket_cpu);
            break;
        }

        if (!handshake_completo) {
            handshake_completo =
                cod_op == OPCODE_HANDSHAKE_CPU_KM &&
                atender_handshake_cpu(socket_cpu, payload, payload_size);

            free(payload);

            if (!handshake_completo) {
                log_error(logger, "La CPU no completó correctamente el handshake");
                break;
            }

            continue;
        }

        bool peticion_atendida = atender_peticion_cpu(cod_op, payload, payload_size, socket_cpu, logger);

        free(payload);

        if (!peticion_atendida) {
            log_error(logger, "No se pudo atender la petición de CPU. Opcode: %d", cod_op);
            break;
        }
    }

    close(socket_cpu);
    return NULL;
}

bool atender_peticion_cpu(uint32_t cod_op,const void* payload,uint32_t payload_size,int socket_actual,t_log* logger) {
    switch (cod_op) {

        case OPCODE_FETCH_INSTRUCTION:
            return atender_fetch_instruccion(socket_actual, payload, payload_size);

        case OPCODE_GET_CONTEXT:
            return atender_solicitud_contexto(socket_actual, payload, payload_size);

        case OPCODE_SAVE_CONTEXT:
            return atender_guardado_contexto(socket_actual, payload, payload_size);

        default:
            log_warning(logger, "CPU envió un opcode desconocido: %d", cod_op);
            return false;
    }
}

void* atender_cliente_memory_stick(void* arg) {
    int socket_memory_stick = *((int*) arg);
    free(arg);
    
    int32_t tamanio_memory_stick;

    if (!recibir_todo(
            socket_memory_stick,
            &tamanio_memory_stick,
            sizeof(tamanio_memory_stick))) {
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

        if (!recibir_todo(
                socket_memory_stick,
                &cod_op,
                sizeof(cod_op))) {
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

bool enviar_codigo_al_scheduler(uint32_t codigo) {
    if (kernel_scheduler_conexion_fd < 0) {
        log_error(logger, "No se pudo avisar al Kernel Scheduler");
        return false;
    }

    if (!enviar_mensaje(kernel_scheduler_conexion_fd, codigo, NULL, 0)) {
        log_error(logger,"No se pudo enviar correctamente el aviso al Kernel Scheduler");
        return false;
    }

    return true;
}

void notificar_memoria_disponible_al_scheduler() {
    if (enviar_codigo_al_scheduler(OPCODE_NEW_MS_AVAILABLE)) {
        log_info(logger, "Se notificó al Kernel Scheduler que hay más memoria disponible");
    }
}

void notificar_memoria_corrupta_al_scheduler() {
    if (enviar_codigo_al_scheduler(OPCODE_MEMORY_CORRUPTED)) {
        log_info(logger, "Se notificó corrupción de memoria al Kernel Scheduler");
    }
}

// CPU
bool atender_handshake_cpu(int socket_cpu,const void* payload,uint32_t payload_size) {

    t_identificacion_cpu identificacion;
    memcpy(&identificacion, payload, sizeof(identificacion));
    identificacion.cpu_id[sizeof(identificacion.cpu_id) - 1] = '\0';

    log_info(logger, "Handshake recibido de CPU %s", identificacion.cpu_id);

    return enviar_mensaje(socket_cpu, OPCODE_ACK, NULL, 0);
}

bool recibir_mensaje_cpu(int socket_cpu,uint32_t* opcode,void** payload,uint32_t* payload_size) {
    t_header header;

    if (!recibir_todo(socket_cpu, &header, sizeof(header))) {
        return false;
    }

    *opcode = header.opcode;
    *payload_size = header.payload_size;
    *payload = NULL;

    if (header.payload_size > MAX_PAYLOAD_SIZE) {
        log_error(logger,
            "Payload demasiado grande enviado por CPU: %u bytes",
            header.payload_size);
        return false;
    }

    if (header.payload_size == 0) {
        return true;
    }

    *payload = malloc(header.payload_size);

    if (*payload == NULL || !recibir_todo(socket_cpu, *payload, header.payload_size)) {
        free(*payload);
        *payload = NULL;
        return false;
    }

    return true;
}

bool enviar_mensaje(int socket,uint32_t opcode,const void* payload,uint32_t payload_size) {
    if (payload_size > 0 && payload == NULL) {
        return false;
    }

    t_header header = {
        .opcode = opcode,
        .payload_size = payload_size
    };

    if (!enviar_todo(socket, &header, sizeof(header))) {
        return false;
    }

    if (payload_size == 0) {
        return true;
    }

    return enviar_todo(socket, payload, payload_size);
}

