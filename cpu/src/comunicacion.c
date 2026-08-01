#include "comunicacion.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netdb.h>

// Las funciones enviar_mensaje, recibir_mensaje, enviar_todo, recibir_todo,
// crear_conexion, crear_servidor, cerrar_conexion, buscar_puerto_en_rango
// vienen de <utils/comunicacion_utils.h>.

// esperar_conexion_rango es un wrapper sobre buscar_puerto_en_rango (misma semantica)
int esperar_conexion_rango(char* ip, char* puerto_base, char* puerto_fin, t_log* logger)
{
    return buscar_puerto_en_rango(ip, puerto_base, puerto_fin, logger);
}

// ---------- Handshake ----------

static int _enviar_handshake(int socket, uint32_t opcode_handshake, void* identificacion, uint32_t ident_size, t_log* logger)
{
    if (enviar_mensaje(socket, opcode_handshake, identificacion, ident_size) <= 0) {
        log_error(logger, "Error enviando handshake");
        return -1;
    }

    uint32_t opcode_resp;
    void*    payload_resp;
    uint32_t size_resp;

    if (recibir_mensaje(socket, &opcode_resp, &payload_resp, &size_resp) <= 0) {
        log_error(logger, "Error recibiendo respuesta del handshake");
        return -1;
    }

    if (opcode_resp == OPCODE_ACK) {
        log_info(logger, "Handshake OK");
    } else {
        log_error(logger, "Handshake rechazado (opcode: 0x%04X)", opcode_resp);
        free(payload_resp);
        return -1;
    }

    free(payload_resp);
    return 0;
}

// ---------- Handshake standalone ----------

int cpu_handshake_km(int socket, char* cpu_id)
{
    t_cpu_identificacion ident;
    memset(&ident, 0, sizeof(ident));
    strncpy(ident.cpu_id, cpu_id, MAX_CPU_ID_LEN - 1);
    return _enviar_handshake(socket, OPCODE_HANDSHAKE_CPU_KM, &ident, sizeof(ident), logger);
}

int cpu_handshake_ks(int socket, char* cpu_id)
{
    t_cpu_identificacion ident;
    memset(&ident, 0, sizeof(ident));
    strncpy(ident.cpu_id, cpu_id, MAX_CPU_ID_LEN - 1);
    return _enviar_handshake(socket, OPCODE_HANDSHAKE_CPU_KS, &ident, sizeof(ident), logger);
}

// ---------- Conexiones a cada módulo ----------

int cpu_conectar_km(char* ip, char* puerto, char* cpu_id, t_log* logger)
{
    log_info(logger, "Conectando a Kernel Memory en %s:%s ...", ip, puerto);
    int sock = crear_conexion(ip, puerto, logger);
    if (sock == -1) {
        log_error(logger, "No se pudo conectar a Kernel Memory");
        return -1;
    }

    if (cpu_handshake_km(sock, cpu_id) != 0) {
        close(sock);
        return -1;
    }

    log_info(logger, "Conectado a Kernel Memory. FD=%d", sock);
    return sock;
}

int cpu_conectar_ks(char* ip, char* puerto, char* cpu_id, t_log* logger)
{
    log_info(logger, "Conectando a Kernel Scheduler en %s:%s ...", ip, puerto);
    int sock = crear_conexion(ip, puerto, logger);
    if (sock == -1) {
        log_error(logger, "No se pudo conectar a Kernel Scheduler");
        return -1;
    }

    if (cpu_handshake_ks(sock, cpu_id) != 0) {
        close(sock);
        return -1;
    }

    log_info(logger, "Conectado a Kernel Scheduler. FD=%d", sock);
    return sock;
}

int cpu_conectar_ms(char* ip, char* puerto, char* cpu_id, t_log* logger)
{
    log_info(logger, "Conectando a Memory Stick en %s:%s ...", ip, puerto);
    int sock = crear_conexion(ip, puerto, logger);
    if (sock == -1) {
        log_error(logger, "No se pudo conectar a Memory Stick");
        return -1;
    }

    t_cpu_identificacion ident;
    memset(&ident, 0, sizeof(ident));
    strncpy(ident.cpu_id, cpu_id, MAX_CPU_ID_LEN - 1);

    if (_enviar_handshake(sock, OPCODE_HANDSHAKE_CPU_KM, &ident, sizeof(ident), logger) != 0) {
        close(sock);
        return -1;
    }

    log_info(logger, "Conectado a Memory Stick. FD=%d", sock);
    return sock;
}

// ============================================================================
// Kernel Scheduler — operaciones
// ============================================================================

int cpu_recibir_proceso(int socket_ks)
{
    log_info(logger, "Esperando PID de Kernel Scheduler...");

    while (1) {
        uint32_t opcode, size;
        void*    payload;

        if (recibir_mensaje(socket_ks, &opcode, &payload, &size) <= 0) {
            log_error(logger, "Kernel Scheduler desconectado");
            return -1;
        }

        if (opcode == OPCODE_EXECUTE_PROCESS) {
            t_ejecutar_proceso* msg = (t_ejecutar_proceso*) payload;
            uint32_t pid = msg->pid;
            log_info(logger, "Recibido PID=%d para ejecutar", pid);
            free(payload);
            return pid;
        }

        if (opcode == OPCODE_WAIT_PROCESS) {
            log_info(logger, "Kernel Scheduler: sin procesos para ejecutar, esperando...");
            free(payload);
            usleep(500000);
            continue;
        }

        if (opcode == OPCODE_INTERRUPT) {
            log_warning(logger, "Interrupcion recibida sin proceso en ejecucion, ignorando");
            free(payload);
            continue;
        }

        log_warning(logger, "Opcodio inesperado de KS: 0x%04X", opcode);
        free(payload);
    }
}

int cpu_devolver_proceso(int socket_ks, uint32_t pid, const char* motivo)
{
    t_proceso_devuelto msg;
    msg.pid = pid;
    memset(msg.motivo, 0, MAX_MOTIVO_LEN);
    strncpy(msg.motivo, motivo, MAX_MOTIVO_LEN - 1);

    if (enviar_mensaje(socket_ks, OPCODE_PROCESS_RETURNED, &msg, sizeof(msg)) <= 0) {
        log_error(logger, "Error devolviendo PID=%d a KS", pid);
        return -1;
    }

    log_info(logger, "PID=%d devuelto a KS. Motivo: %s", pid, motivo);
    return 0;
}

int cpu_check_interrupt(int socket_ks, t_tipo_interrupcion* tipo)
{
    uint32_t opcode, size;
    void*    payload;

    char peek_byte;
    int bytes;
    do {
        bytes = recv(socket_ks, &peek_byte, 1, MSG_PEEK | MSG_DONTWAIT);
    } while (bytes < 0 && errno == EINTR);
    if (bytes > 0) {
        // hay datos → leer mensaje abajo
    } else if (bytes == 0) {
        return -1;
    } else if (bytes < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        return 0;
    } else {
        log_error(logger, "cpu_check_interrupt: error en peek (errno=%d)", errno);
        return -1;
    }

    if (recibir_mensaje(socket_ks, &opcode, &payload, &size) <= 0) {
        return -1;
    }

    if (opcode == OPCODE_INTERRUPT) {
        t_interrupcion* msg = (t_interrupcion*) payload;
        *tipo = msg->tipo;
        free(payload);
        return 1;
    }

    if (opcode == OPCODE_EXECUTE_PROCESS) {
        log_warning(logger, "cpu_check_interrupt: OPCODE_EXECUTE_PROCESS recibido mid-ejecucion. Descartando (BUG KS?).");
    } else if (opcode == OPCODE_WAIT_PROCESS) {
        log_warning(logger, "cpu_check_interrupt: OPCODE_WAIT_PROCESS recibido mid-ejecucion. Descartando.");
    } else {
        log_warning(logger, "cpu_check_interrupt: opcode 0x%04X inesperado mid-ejecucion. Descartando.", opcode);
    }
    free(payload);
    return 0;
}

// ============================================================================
// Syscalls (CPU → KS)
// ============================================================================

static int _enviar_syscall_generica(int socket_ks, uint32_t pid, const char* motivo, uint32_t opcode_syscall, void* payload_syscall, uint32_t size_syscall)
{
    t_proceso_devuelto devuelto;
    devuelto.pid = pid;
    memset(devuelto.motivo, 0, MAX_MOTIVO_LEN);
    strncpy(devuelto.motivo, motivo, MAX_MOTIVO_LEN - 1);

    uint32_t total_size = sizeof(t_header) + sizeof(devuelto) + sizeof(t_header) + size_syscall;
    void* buffer = malloc(total_size);

    t_header h1 = { .opcode = OPCODE_PROCESS_RETURNED, .payload_size = sizeof(devuelto) };
    t_header h2 = { .opcode = opcode_syscall,         .payload_size = size_syscall };

    memcpy(buffer, &h1, sizeof(t_header));
    memcpy((char*)buffer + sizeof(t_header), &devuelto, sizeof(devuelto));
    memcpy((char*)buffer + sizeof(t_header) + sizeof(devuelto), &h2, sizeof(t_header));
    if (size_syscall > 0 && payload_syscall != NULL) {
        memcpy((char*)buffer + sizeof(t_header) + sizeof(devuelto) + sizeof(t_header), payload_syscall, size_syscall);
    }

    int resultado = enviar_todo(socket_ks, buffer, total_size);
    free(buffer);
    return resultado;
}

int cpu_syscall_mutex_create(int socket_ks, uint32_t pid, const char* nombre)
{
    uint32_t nombre_len = strlen(nombre) + 1;
    uint32_t size = sizeof(uint32_t) + sizeof(uint32_t) + nombre_len;

    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &nombre_len, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, nombre, nombre_len);

    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_MUTEX_CREATE, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_mutex_lock(int socket_ks, uint32_t pid, const char* nombre)
{
    uint32_t nombre_len = strlen(nombre) + 1;
    uint32_t size = sizeof(uint32_t) + sizeof(uint32_t) + nombre_len;

    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &nombre_len, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, nombre, nombre_len);

    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_MUTEX_LOCK, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_mutex_unlock(int socket_ks, uint32_t pid, const char* nombre)
{
    uint32_t nombre_len = strlen(nombre) + 1;
    uint32_t size = sizeof(uint32_t) + sizeof(uint32_t) + nombre_len;

    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &nombre_len, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, nombre, nombre_len);

    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_MUTEX_UNLOCK, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_mem_alloc(int socket_ks, uint32_t pid, uint32_t segment_id, uint32_t tamanio)
{
    uint32_t size = sizeof(uint32_t) * 3;
    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &segment_id, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &tamanio, sizeof(uint32_t));

    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_MEM_ALLOC, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_mem_free(int socket_ks, uint32_t pid, uint32_t segment_id)
{
    uint32_t size = sizeof(uint32_t) * 2;
    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &segment_id, sizeof(uint32_t));

    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_MEM_FREE, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_sleep(int socket_ks, uint32_t pid, uint32_t tiempo_ms)
{
    uint32_t size = sizeof(uint32_t) * 2;
    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &tiempo_ms, sizeof(uint32_t));

    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_SLEEP, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_stdout(int socket_ks, uint32_t pid, uint32_t dir_logica, uint32_t tamanio)
{
    uint32_t size = sizeof(uint32_t) * 3;
    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &dir_logica, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &tamanio, sizeof(uint32_t));

    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_STDOUT, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_stdin(int socket_ks, uint32_t pid, uint32_t dir_logica, uint32_t tamanio)
{
    uint32_t size = sizeof(uint32_t) * 3;
    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &dir_logica, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &tamanio, sizeof(uint32_t));

    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_STDIN, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_init_proc(int socket_ks, uint32_t pid_caller, uint32_t pid_hijo, uint32_t prioridad, const char* path)
{
    uint32_t path_len = strlen(path) + 1;
    uint32_t size = sizeof(uint32_t) * 3 + path_len;

    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid_hijo, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &prioridad, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &path_len, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, path, path_len);

    int r = _enviar_syscall_generica(socket_ks, pid_caller, "SYSCALL", OPCODE_SYSCALL_INIT_PROC, buffer, size);
    free(buffer);
    return r;
}

int cpu_syscall_exit(int socket_ks, uint32_t pid)
{
    uint32_t size = sizeof(uint32_t);
    int r = _enviar_syscall_generica(socket_ks, pid, "SYSCALL", OPCODE_SYSCALL_EXIT, (void*)&pid, size);
    return r;
}

// ============================================================================
// Kernel Memory — operaciones
// ============================================================================

int cpu_fetch_instruccion(int socket_km, uint32_t pid, uint32_t pc, char** instruccion)
{
    t_fetch_instruccion fetch;
    fetch.pid = pid;
    fetch.program_counter = pc;

    if (enviar_mensaje(socket_km, OPCODE_FETCH_INSTRUCTION, &fetch, sizeof(fetch)) <= 0) {
        log_error(logger, "Error enviando FETCH_INSTRUCTION");
        return -1;
    }

    uint32_t opcode, size;
    void*    payload;

    if (recibir_mensaje(socket_km, &opcode, &payload, &size) <= 0) {
        log_error(logger, "Error recibiendo INSTRUCTION_RSP");
        return -1;
    }

    if (opcode == OPCODE_INSTRUCTION_RSP) {
        *instruccion = strdup((char*)payload);
        free(payload);
        return 0;
    }

    free(payload);
    log_error(logger, "Respuesta inesperada de KM: 0x%04X", opcode);
    return -1;
}

int cpu_obtener_contexto(int socket_km, uint32_t pid, t_contexto_cpu* contexto)
{
    if (enviar_mensaje(socket_km, OPCODE_GET_CONTEXT, &pid, sizeof(pid)) <= 0) {
        log_error(logger, "Error enviando GET_CONTEXT");
        return -1;
    }

    uint32_t opcode, size;
    void*    payload;

    if (recibir_mensaje(socket_km, &opcode, &payload, &size) <= 0) {
        log_error(logger, "Error recibiendo CONTEXT_RSP");
        return -1;
    }

    if (opcode == OPCODE_CONTEXT_RSP && size >= sizeof(t_contexto_cpu)) {
        memcpy(contexto, payload, sizeof(t_contexto_cpu));
        log_info(logger, "## PID: %u - PC recibido en CONTEXT_RSP: %u", pid, contexto->pc);
        free(payload);
        return 0;
    }

    free(payload);
    log_error(logger, "Respuesta inesperada de KM: 0x%04X", opcode);
    return -1;
}

int cpu_obtener_tabla_segmentos(int socket_km, uint32_t pid, t_segmento** tabla, uint32_t* cantidad)
{
    if (tabla == NULL || cantidad == NULL) {
        return -1;
    }
    *tabla    = NULL;
    *cantidad = 0;

    uint32_t pid_envio = pid;
    if (enviar_mensaje(socket_km, OPCODE_SEGMENT_TABLE, &pid_envio, sizeof(pid_envio)) <= 0) {
        log_error(logger, "Error enviando SEGMENT_TABLE");
        return -1;
    }

    uint32_t opcode, size;
    void*    payload;

    if (recibir_mensaje(socket_km, &opcode, &payload, &size) <= 0) {
        log_error(logger, "Error recibiendo SEGMENT_TABLE_RSP");
        return -1;
    }

    if (opcode != OPCODE_SEGMENT_TABLE || size < sizeof(t_segment_table)) {
        free(payload);
        log_error(logger, "Respuesta inesperada de KM: opcode=0x%04X size=%u", opcode, size);
        return -1;
    }

    t_segment_table* hdr = (t_segment_table*) payload;
    if (hdr->cantidad == 0) {
        free(payload);
        return 0;
    }

    size_t esperado = sizeof(t_segment_table) + (size_t) hdr->cantidad * sizeof(t_segmento);
    if ((size_t) size < esperado) {
        free(payload);
        log_error(logger, "SEGMENT_TABLE: payload chico (size=%u esperado>=%zu)", size, esperado);
        return -1;
    }

    *tabla    = malloc((size_t) hdr->cantidad * sizeof(t_segmento));
    *cantidad = hdr->cantidad;
    memcpy(*tabla, hdr->segmentos, (size_t) hdr->cantidad * sizeof(t_segmento));

    free(payload);
    return 0;
}

int cpu_guardar_contexto(int socket_km, uint32_t pid, t_contexto_cpu* contexto)
{
    log_info(logger, "## PID: %u - PC enviado en SAVE_CONTEXT: %u", pid, contexto->pc);
    uint32_t size = sizeof(uint32_t) + sizeof(t_contexto_cpu);
    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &pid, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, contexto, sizeof(t_contexto_cpu));

    if (enviar_mensaje(socket_km, OPCODE_SAVE_CONTEXT, buffer, size) <= 0) {
        free(buffer);
        log_error(logger, "Error enviando SAVE_CONTEXT");
        return -1;
    }
    free(buffer);

    uint32_t opcode, p_size;
    void*    payload;

    if (recibir_mensaje(socket_km, &opcode, &payload, &p_size) <= 0) {
        log_error(logger, "Error recibiendo ACK de SAVE_CONTEXT");
        return -1;
    }

    if (opcode == OPCODE_ACK) {
        free(payload);
        return 0;
    }

    free(payload);
    log_error(logger, "Respuesta inesperada en SAVE_CONTEXT: 0x%04X", opcode);
    return -1;
}

// ============================================================================
// Memory Stick — operaciones
// ============================================================================

int cpu_ms_leer(int socket_ms, uint32_t dir_fisica, uint32_t tamanio, void** datos, uint32_t* tamanio_leido)
{
    *datos         = NULL;
    *tamanio_leido = 0;

    t_ms_leer solicitud;
    solicitud.direccion_fisica = dir_fisica;
    solicitud.tamanio          = tamanio;

    if (enviar_mensaje(socket_ms, OPCODE_MS_READ, &solicitud, sizeof(solicitud)) <= 0) {
        log_error(logger, "Error enviando MS_READ");
        return -1;
    }

    uint32_t opcode, size;
    void*    payload;

    if (recibir_mensaje(socket_ms, &opcode, &payload, &size) <= 0) {
        log_error(logger, "Error recibiendo MS_READ_RSP");
        return -1;
    }

    if (opcode == OPCODE_MS_READ_RSP) {
        *datos        = payload;
        *tamanio_leido = size;
        return 0;
    }

    free(payload);
    log_error(logger, "Respuesta inesperada de MS: 0x%04X", opcode);
    return -1;
}

int cpu_ms_escribir(int socket_ms, uint32_t dir_fisica, uint32_t tamanio, void* datos)
{
    uint32_t size = sizeof(uint32_t) * 2 + tamanio;
    void* buffer = malloc(size);
    uint32_t offset = 0;
    memcpy((char*)buffer + offset, &dir_fisica, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, &tamanio, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy((char*)buffer + offset, datos, tamanio);

    if (enviar_mensaje(socket_ms, OPCODE_MS_WRITE, buffer, size) <= 0) {
        free(buffer);
        log_error(logger, "Error enviando MS_WRITE");
        return -1;
    }
    free(buffer);

    uint32_t opcode, p_size;
    void*    payload;

    if (recibir_mensaje(socket_ms, &opcode, &payload, &p_size) <= 0) {
        log_error(logger, "Error recibiendo ACK de MS_WRITE");
        return -1;
    }

    if (opcode == OPCODE_ACK) {
        free(payload);
        return 0;
    }

    free(payload);
    log_error(logger, "Respuesta inesperada en MS_WRITE: 0x%04X", opcode);
    return -1;
}

// ============================================================================
// Gestión dinámica de Memory Sticks
// ============================================================================

int cpu_procesar_nuevo_ms(int socket_km, t_list** lista_ms, char* cpu_id, t_log* logger)
{
    uint32_t opcode, size;
    void*    payload;

    char peek_byte;
    int bytes;
    do {
        bytes = recv(socket_km, &peek_byte, 1, MSG_PEEK | MSG_DONTWAIT);
    } while (bytes < 0 && errno == EINTR);
    if (bytes > 0) {
        // hay datos → leer mensaje abajo
    } else if (bytes == 0) {
        return -1;
    } else if (bytes < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        return 0;
    } else {
        return -1;
    }

    if (recibir_mensaje(socket_km, &opcode, &payload, &size) <= 0) {
        return -1;
    }

    if (opcode != OPCODE_NEW_MS_INFO) {
        free(payload);
        return 0;
    }

    if (size < sizeof(uint32_t) * 4) {
        log_error(logger, "NEW_MS_INFO: payload demasiado chico (%u bytes)", size);
        free(payload);
        return -1;
    }

    uint32_t ip_len;
    uint32_t puerto;
    uint32_t base;
    uint32_t tamanio_ms;
    memcpy(&ip_len,    payload,                                     sizeof(uint32_t));
    memcpy(&puerto,    (char*)payload + sizeof(uint32_t),           sizeof(uint32_t));
    memcpy(&base,      (char*)payload + sizeof(uint32_t) * 2,       sizeof(uint32_t));
    memcpy(&tamanio_ms,(char*)payload + sizeof(uint32_t) * 3,       sizeof(uint32_t));

    if (ip_len == 0 || ip_len >= 64 ||
        (sizeof(uint32_t) * 4 + ip_len) > size) {
        log_error(logger, "NEW_MS_INFO: ip_len inválido (%u, size=%u)", ip_len, size);
        free(payload);
        return -1;
    }

    char ip[64];
    memset(ip, 0, sizeof(ip));
    memcpy(ip, (char*)payload + sizeof(uint32_t) * 4, ip_len);
    ip[ip_len] = '\0';
    free(payload);

    char puerto_str[10];
    snprintf(puerto_str, sizeof(puerto_str), "%d", puerto);
    log_info(logger, "Nuevo Memory Stick detectado: %s:%s (base=%u, tamanio=%u)",
             ip, puerto_str, base, tamanio_ms);

    int socket_ms = cpu_conectar_ms(ip, puerto_str, cpu_id, logger);
    if (socket_ms == -1) {
        log_error(logger, "No se pudo conectar al nuevo Memory Stick");
        return -1;
    }

    t_ms_conexion* nuevo_ms = malloc(sizeof(t_ms_conexion));
    nuevo_ms->socket  = socket_ms;
    nuevo_ms->base    = base;
    nuevo_ms->tamanio = tamanio_ms;

    if (*lista_ms == NULL) {
        *lista_ms = list_create();
    }
    list_add(*lista_ms, nuevo_ms);

    log_info(logger, "Memory Stick agregado (FD=%d). Total: %d", socket_ms, list_size(*lista_ms));
    return socket_ms;
}

void ms_destruir_lista(t_list* lista_ms)
{
    for (int i = 0; i < list_size(lista_ms); i++) {
        t_ms_conexion* ms = list_get(lista_ms, i);
        close(ms->socket);
        free(ms);
    }
    list_destroy(lista_ms);
}
