#include "comunicacion.h"
#include "operaciones.h"

#define MAX_PAYLOAD_SIZE (64U * 1024U * 1024U)

int kernel_scheduler_conexion_fd = -1;
static pthread_mutex_t mutex_registro_memory_stick = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mutex_envio_scheduler = PTHREAD_MUTEX_INITIALIZER;

void* atender_hilo_kernel_scheduler(void* arg){
    int kernel_scheduler_fd = inicializarPuerto(config_kernel_memory.puerto_kernel_scheduler);
    if (kernel_scheduler_fd == -1) {
        log_error(logger, "No se pudo iniciar el servidor para Kernel Scheduler");
        return NULL;
    }

    log_info(logger, "Escuchando Kernel Scheduler");

    int socket_scheduler = escucharPuerto(kernel_scheduler_fd);

    // Valido que se haya conectado
    if (socket_scheduler != -1){ // Se conecta bien
        t_header handshake;

        if (!recibir_todo(socket_scheduler, &handshake, sizeof(handshake)) ||
            handshake.opcode != OPCODE_HANDSHAKE_KS ||
            handshake.payload_size != 0) {

            log_error(logger, "Handshake invalido de Kernel Scheduler");
            close(socket_scheduler);
            return NULL;
        }

        pthread_mutex_lock(&mutex_envio_scheduler);
        bool handshake_confirmado = enviar_mensaje(socket_scheduler, OPCODE_ACK, NULL, 0);
        if (handshake_confirmado) {
            kernel_scheduler_conexion_fd = socket_scheduler;
        }
        pthread_mutex_unlock(&mutex_envio_scheduler);

        if (!handshake_confirmado) {
            log_error(logger, "No se pudo confirmar el handshake de Kernel Scheduler");
            close(socket_scheduler);
            return NULL;
        }

        log_info(logger,"## Kernel Scheduler Conectado - FD del socket: %d",socket_scheduler);

        pthread_mutex_lock(&mutex_memory_sticks);
        bool hay_memory_sticks = list_size(memory_sticks) > 0;
        pthread_mutex_unlock(&mutex_memory_sticks);

        if (hay_memory_sticks) {
            notificar_memoria_disponible_al_scheduler();
        }

        while(1) {
            t_header header;
            void* payload = NULL;

            if (!recibir_todo(socket_scheduler, &header, sizeof(header))) {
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

                if (!recibir_todo(socket_scheduler, payload, header.payload_size)) {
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
                socket_scheduler,
                logger);

            free(payload);
        }

        pthread_mutex_lock(&mutex_envio_scheduler);
        if (kernel_scheduler_conexion_fd == socket_scheduler) {
            kernel_scheduler_conexion_fd = -1;
        }
        pthread_mutex_unlock(&mutex_envio_scheduler);

        close(socket_scheduler);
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
    (void) socket;

    if (payload_size != 0) {
        log_error(logger,
            "Tamaño inválido para confirmar compactación: %u",
            payload_size);
        return;
    }

    if (compactar_memoria()) {
        if (!enviar_al_scheduler(OPCODE_COMPACT_FINISHED, NULL, 0)) {
            log_error(logger, "No se pudo confirmar la finalización de la compactación");
        }
    } else {
        log_error(logger,"No se pudo completar la compactación");
    }
}

void* atender_hilo_swap(void* arg){
    int swap_fd = inicializarPuerto(config_get_string_value(aConfig, "PUERTO_SWAP"));
    if (swap_fd < 0) {
        log_error(logger, "No se pudo iniciar el servidor para SWAP");
        return NULL;
    }

    log_info(logger, "Escuchando Swap");

    int socket_swap = escucharPuerto(swap_fd);
    close(swap_fd);

    if (socket_swap < 0) {
        log_error(logger, "ERROR no se pudo conectar con swap");
        return NULL;
    }

    t_header header;
    t_swap_identificacion identificacion;

    if (!recibir_todo(socket_swap, &header, sizeof(header)) ||
        header.opcode != OPCODE_HANDSHAKE_SWAP ||
        header.payload_size != sizeof(identificacion) ||
        !recibir_todo(socket_swap, &identificacion, sizeof(identificacion))) {

        log_error(logger, "Handshake inválido de SWAP");
        close(socket_swap);
        return NULL;
    }

    if (identificacion.block_size == 0 ||
        identificacion.swap_size < identificacion.block_size) {

        log_error(logger,
            "Configuración inválida de SWAP. Block size: %u - Swap size: %u",
            identificacion.block_size,
            identificacion.swap_size);
        close(socket_swap);
        return NULL;
    }

    tamanio_bloque_swap = identificacion.block_size;
    tamanio_swap_total = identificacion.swap_size;
    inicializar_bitmap_swap(tamanio_swap_total, tamanio_bloque_swap);

    if (!enviar_mensaje(socket_swap, OPCODE_ACK, NULL, 0)) {
        log_error(logger, "No se pudo confirmar el handshake de SWAP");
        close(socket_swap);
        return NULL;
    }

    swap_conexion_fd = socket_swap;
    log_info(logger,
        "SWAP conectado. Block size: %u - Swap size: %u",
        tamanio_bloque_swap,
        tamanio_swap_total);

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

    desregistrar_cpu(socket_cpu);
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

        case OPCODE_SEGMENT_TABLE:
            return atender_solicitud_tabla_segmentos(socket_actual, payload, payload_size);

        default:
            log_error(logger, "CPU envió un opcode desconocido: %d", cod_op);
            return false;
    }
}

void* atender_cliente_memory_stick(void* arg) {
    int socket_memory_stick = *((int*) arg);
    free(arg);

    t_header handshake;
    t_ms_identificacion identificacion;

    if (!recibir_todo(socket_memory_stick, &handshake, sizeof(handshake)) ||
        handshake.opcode != OPCODE_HANDSHAKE_MS ||
        handshake.payload_size != sizeof(identificacion) ||
        !recibir_todo(
            socket_memory_stick,
            &identificacion,
            sizeof(identificacion))) {

        log_error(logger, "Handshake inválido de Memory Stick");
        close(socket_memory_stick);
        return NULL;
    }

    if (identificacion.tamanio_bytes == 0 ||
        identificacion.puerto_cpus == 0 ||
        identificacion.puerto_cpus > 65535) {

        log_error(logger,
            "Identificación inválida de Memory Stick. Tamaño: %u - Puerto CPUs: %u",
            identificacion.tamanio_bytes,
            identificacion.puerto_cpus);
        close(socket_memory_stick);
        return NULL;
    }

    if (!registrar_memory_stick(
            socket_memory_stick,
            identificacion.tamanio_bytes,
            identificacion.puerto_cpus)) {

        close(socket_memory_stick);
        return NULL;
    }

    if (!enviar_mensaje(socket_memory_stick, OPCODE_ACK, NULL, 0)) {
        log_error(logger, "No se pudo confirmar el handshake de Memory Stick");
        manejar_desconexion_memory_stick(socket_memory_stick);
        return NULL;
    }

    log_info(logger,
        "## Memory Stick de %u bytes Conectada",
        identificacion.tamanio_bytes);

    /*
     * Desde este punto el socket pertenece a t_memory_stick. Las operaciones
     * sincrónicas de lectura y escritura son las únicas que reciben respuestas.
     */
    return NULL;
}

bool registrar_memory_stick(
    int socket,
    uint32_t tamanio,
    uint32_t puerto_cpus
) {
    t_memory_stick* memory_stick = malloc(sizeof(t_memory_stick));

    if (memory_stick == NULL) {
        log_error(logger, "No se pudo reservar memoria para registrar el Memory Stick");
        return false;
    }

    memory_stick->socket = socket;
    memory_stick->tamanio = tamanio;
    memory_stick->puerto_cpus = puerto_cpus;
    memory_stick->disponible = true;

    pthread_mutex_init(&memory_stick->mutex_socket,NULL);

    pthread_mutex_lock(&mutex_registro_memory_stick);
    pthread_mutex_lock(&mutex_memory_sticks);

    memory_stick->base_global = tamanio_memoria_total;

    list_add(memory_sticks, memory_stick);

    uint32_t base_asignada = memory_stick->base_global;

    tamanio_memoria_total += tamanio;

    pthread_mutex_unlock(&mutex_memory_sticks);

    agregar_hueco_libre(memory_stick->base_global, memory_stick->tamanio);
    pthread_mutex_unlock(&mutex_registro_memory_stick);

    notificar_memoria_disponible_al_scheduler();

    notificar_nuevo_ms_a_cpus(base_asignada, tamanio, puerto_cpus);

    return true;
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
    bool desconexion_nueva = false;

    pthread_mutex_lock(&mutex_memory_sticks);

    for (int i = 0; i < list_size(memory_sticks); i++) {
        t_memory_stick* memory_stick = list_get(memory_sticks, i);

        if (memory_stick->socket == socket && memory_stick->disponible) {
            memory_stick->disponible = false;
            memory_stick->socket = -1;
            desconexion_nueva = true;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_memory_sticks);

    if (desconexion_nueva) {
        close(socket);
        log_error(logger, "Memory Stick desconectado: la memoria se considera corrupta");
        notificar_memoria_corrupta_al_scheduler();
    }
}

bool enviar_al_scheduler(uint32_t opcode, const void* payload, uint32_t payload_size) {
    pthread_mutex_lock(&mutex_envio_scheduler);

    if (kernel_scheduler_conexion_fd < 0) {
        pthread_mutex_unlock(&mutex_envio_scheduler);
        return false;
    }

    if (!enviar_mensaje(kernel_scheduler_conexion_fd, opcode, payload, payload_size)) {
        log_error(logger,"No se pudo enviar correctamente el mensaje al Kernel Scheduler");
        pthread_mutex_unlock(&mutex_envio_scheduler);
        return false;
    }

    pthread_mutex_unlock(&mutex_envio_scheduler);
    return true;
}

void notificar_memoria_disponible_al_scheduler() {
    if (enviar_al_scheduler(OPCODE_NEW_MS_AVAILABLE, NULL, 0)) {
        log_info(logger, "Se notificó al Kernel Scheduler que hay más memoria disponible");
    }
}

void notificar_memoria_corrupta_al_scheduler() {
    if (enviar_al_scheduler(OPCODE_MEMORY_CORRUPTED, NULL, 0)) {
        log_info(logger, "Se notificó corrupción de memoria al Kernel Scheduler");
    }
}

// CPU
bool atender_handshake_cpu(int socket_cpu,const void* payload,uint32_t payload_size) {

    t_identificacion_cpu identificacion;
    memcpy(&identificacion, payload, sizeof(identificacion));
    identificacion.cpu_id[sizeof(identificacion.cpu_id) - 1] = '\0';

    log_info(logger, "## CPU %s Conectada", identificacion.cpu_id);

    if (!enviar_mensaje(socket_cpu, OPCODE_ACK, NULL, 0)) {
        return false;
    }

    registrar_cpu(socket_cpu);

    notificar_todos_los_ms_a_cpu(socket_cpu);

    return true;
}

void registrar_cpu(int socket) {
    pthread_mutex_lock(&mutex_cpus_conectadas);
    list_add(cpus_conectadas, (void*)(intptr_t) socket);
    pthread_mutex_unlock(&mutex_cpus_conectadas);
}

void desregistrar_cpu(int socket) {
    pthread_mutex_lock(&mutex_cpus_conectadas);
    for (int i = 0; i < list_size(cpus_conectadas); i++) {
        int s = (int)(intptr_t) list_get(cpus_conectadas, i);
        if (s == socket) {
            list_remove(cpus_conectadas, i);
            break;
        }
    }
    pthread_mutex_unlock(&mutex_cpus_conectadas);
}

void notificar_nuevo_ms_a_cpus(uint32_t base, uint32_t tamanio, uint32_t puerto_cpus) {
    char ip_str[64] = "127.0.0.1";
    uint32_t ip_len = (uint32_t) strlen(ip_str);

    uint32_t payload_size = sizeof(uint32_t) * 4 + ip_len;
    char* payload = malloc(payload_size);

    uint32_t offset = 0;
    memcpy(payload + offset, &ip_len, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy(payload + offset, &puerto_cpus, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy(payload + offset, &base, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy(payload + offset, &tamanio, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy(payload + offset, ip_str, ip_len);

    pthread_mutex_lock(&mutex_cpus_conectadas);
    int n_cpus = list_size(cpus_conectadas);

    for (int i = 0; i < n_cpus; i++) {
        int s = (int)(intptr_t) list_get(cpus_conectadas, i);
        if (!enviar_mensaje(s, OPCODE_NEW_MS_INFO, payload, payload_size)) {
            log_warning(logger, "No se pudo notificar nuevo MS a CPU en socket %d", s);
        } else {
            log_info(logger, "Notificado nuevo MS (base=%u, tam=%u, puerto=%u) a CPU en socket %d",
                     base, tamanio, puerto_cpus, s);
        }
    }
    pthread_mutex_unlock(&mutex_cpus_conectadas);

    free(payload);
}

void notificar_todos_los_ms_a_cpu(int socket_cpu) {
    pthread_mutex_lock(&mutex_memory_sticks);
    int n_ms = list_size(memory_sticks);
    t_memory_stick** snapshot = NULL;

    if (n_ms > 0) {
        snapshot = malloc(sizeof(t_memory_stick*) * n_ms);
        for (int i = 0; i < n_ms; i++) {
            snapshot[i] = (t_memory_stick*) list_get(memory_sticks, i);
        }
    }
    pthread_mutex_unlock(&mutex_memory_sticks);

    for (int i = 0; i < n_ms; i++) {
        notificar_nuevo_ms_a_cpus(snapshot[i]->base_global, snapshot[i]->tamanio, snapshot[i]->puerto_cpus);
    }

    if (snapshot) free(snapshot);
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

