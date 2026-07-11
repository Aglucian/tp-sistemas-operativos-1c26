#include "instrucciones.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_TOKENS 6
#define MS_SELECCIONADO_POR_DEFECTO 0

// ============================================================================
// Helpers de strings y tokenización
// ============================================================================

static char* _trim_inicio(char* s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    return s;
}

static void _trim_final(char* s)
{
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char) s[len - 1])) {
        s[len - 1] = '\0';
        len--;
    }
}

static int _tokenizar(char* linea, char* tokens[], int max_tokens)
{
    char* limpia = _trim_inicio(linea);
    _trim_final(limpia);

    if (*limpia == '\0') return 0;

    int n = 0;
    char* ctx = NULL;
    char* tok = strtok_r(limpia, " \t", &ctx);
    while (tok != NULL && n < max_tokens) {
        tokens[n++] = tok;
        tok = strtok_r(NULL, " \t", &ctx);
    }
    return n;
}

// ============================================================================
// Resolución de registros
// Devuelve puntero al campo (para escribir o leer) y un flag es_8bit.
// Retorna 0 si OK, -1 si registro desconocido.
// ============================================================================

static int _campo_registro(const char* nombre, t_contexto_cpu* ctx,
                           void** campo_out, int* es_8bit_out, int* es_pc_out)
{
    *es_8bit_out = 0;
    *es_pc_out   = 0;

    if (strcmp(nombre, "PC") == 0) {
        *campo_out = &ctx->pc;  *es_pc_out = 1; return 0;
    }
    if (strcmp(nombre, "AX") == 0) { *campo_out = &ctx->ax;  *es_8bit_out = 1; return 0; }
    if (strcmp(nombre, "BX") == 0) { *campo_out = &ctx->bx;  *es_8bit_out = 1; return 0; }
    if (strcmp(nombre, "CX") == 0) { *campo_out = &ctx->cx;  *es_8bit_out = 1; return 0; }
    if (strcmp(nombre, "DX") == 0) { *campo_out = &ctx->dx;  *es_8bit_out = 1; return 0; }
    if (strcmp(nombre, "EAX") == 0) { *campo_out = &ctx->eax; return 0; }
    if (strcmp(nombre, "EBX") == 0) { *campo_out = &ctx->ebx; return 0; }
    if (strcmp(nombre, "ECX") == 0) { *campo_out = &ctx->ecx; return 0; }
    if (strcmp(nombre, "EDX") == 0) { *campo_out = &ctx->edx; return 0; }
    if (strcmp(nombre, "SI") == 0) { *campo_out = &ctx->si;  return 0; }
    if (strcmp(nombre, "DI") == 0) { *campo_out = &ctx->di;  return 0; }

    return -1;
}

static uint32_t _leer_registro(const char* nombre, t_contexto_cpu* ctx)
{
    void*  campo;
    int    es_8bit, es_pc;
    if (_campo_registro(nombre, ctx, &campo, &es_8bit, &es_pc) != 0) {
        return 0;
    }
    if (es_8bit) {
        uint8_t  v = *(uint8_t*) campo;
        return (uint32_t) v;
    }
    return *(uint32_t*) campo;
}

static int _escribir_registro(const char* nombre, t_contexto_cpu* ctx, uint32_t valor)
{
    void*  campo;
    int    es_8bit, es_pc;
    if (_campo_registro(nombre, ctx, &campo, &es_8bit, &es_pc) != 0) {
        return -1;
    }
    if (es_8bit) {
        *(uint8_t*) campo = (uint8_t) (valor & 0xFF);
    } else {
        *(uint32_t*) campo = valor;
    }
    return 0;
}

// ============================================================================
// Resolución de operandos
// Si empieza con dígito, es literal. Si no, es registro.
// ============================================================================

static int _resolver_operando(const char* token, t_contexto_cpu* ctx, uint32_t* valor_out)
{
    if (isdigit((unsigned char) token[0]) || (token[0] == '-' && isdigit((unsigned char) token[1]))) {
        *valor_out = (uint32_t) atoi(token);
        return 0;
    }
    *valor_out = _leer_registro(token, ctx);
    return 0;
}

static int _es_literal_numerico(const char* token)
{
    if (*token == '\0') return 0;
    const char* p = token;
    if (*p == '-') p++;
    while (*p) {
        if (!isdigit((unsigned char) *p)) return 0;
        p++;
    }
    return 1;
}

// ============================================================================
// Selección de Memory Stick
// Por ahora siempre el primero de la lista. Dejar round-robin para otro PR.
// ============================================================================

static t_ms_conexion* _ms_primero(t_list* lista_ms)
{
    if (lista_ms == NULL || list_size(lista_ms) == 0) return NULL;
    return (t_ms_conexion*) list_get(lista_ms, MS_SELECCIONADO_POR_DEFECTO);
}

// ============================================================================
// Handlers de instrucciones locales
// ============================================================================

static t_resultado_instruccion _ejecutar_noop(void)
{
    return R_CONTINUAR;
}

static t_resultado_instruccion _ejecutar_set(char* tokens[], int n, t_contexto_cpu* ctx, t_log* logger)
{
    if (n < 3) {
        log_warning(logger, "SET con operandos insuficientes");
        return R_CONTINUAR;
    }
    if (!_es_literal_numerico(tokens[2])) {
        log_warning(logger, "SET espera literal numérico como valor, recibí '%s'", tokens[2]);
        return R_CONTINUAR;
    }
    uint32_t valor = (uint32_t) atoi(tokens[2]);
    if (strcmp(tokens[1], "PC") == 0) {
        ctx->pc = valor;
        return R_JUMP;
    }
    if (_escribir_registro(tokens[1], ctx, valor) != 0) {
        log_error(logger, "SET a registro inválido: '%s'", tokens[1]);
        return R_ERROR;
    }
    return R_CONTINUAR;
}

static t_resultado_instruccion _ejecutar_aritmetica(
    char* tokens[], int n, t_contexto_cpu* ctx, t_log* logger, int es_suma)
{
    if (n < 3) {
        log_warning(logger, "Aritmética con operandos insuficientes");
        return R_CONTINUAR;
    }
    uint32_t origen = _leer_registro(tokens[2], ctx);
    uint32_t destino_actual = _leer_registro(tokens[1], ctx);
    int64_t resultado_64 = es_suma
        ? (int64_t) destino_actual + (int64_t) origen
        : (int64_t) destino_actual - (int64_t) origen;
    uint32_t resultado = (uint32_t) resultado_64;
    if (_escribir_registro(tokens[1], ctx, resultado) != 0) {
        log_error(logger, "Registro destino inválido: '%s'", tokens[1]);
        return R_ERROR;
    }
    return R_CONTINUAR;
}

static t_resultado_instruccion _ejecutar_sum(char* tokens[], int n, t_contexto_cpu* ctx, t_log* logger)
{
    return _ejecutar_aritmetica(tokens, n, ctx, logger, 1);
}

static t_resultado_instruccion _ejecutar_sub(char* tokens[], int n, t_contexto_cpu* ctx, t_log* logger)
{
    return _ejecutar_aritmetica(tokens, n, ctx, logger, 0);
}

static t_resultado_instruccion _ejecutar_jnz(char* tokens[], int n, t_contexto_cpu* ctx, t_log* logger)
{
    if (n < 3) {
        log_warning(logger, "JNZ con operandos insuficientes");
        return R_CONTINUAR;
    }
    if (!_es_literal_numerico(tokens[2])) {
        log_warning(logger, "JNZ espera literal numérico como destino, recibí '%s'", tokens[2]);
        return R_CONTINUAR;
    }
    uint32_t valor_reg = _leer_registro(tokens[1], ctx);
    if (valor_reg != 0) {
        ctx->pc = (uint32_t) atoi(tokens[2]);
        return R_JUMP;
    }
    return R_CONTINUAR;
}

static t_resultado_instruccion _manejar_error_ejecucion(
    t_ejecucion* ejec, t_contexto_cpu* ctx)
{
    cpu_guardar_contexto(ejec->socket_km, ejec->pid, ctx);
    cpu_devolver_proceso(ejec->socket_ks, ejec->pid, "EXIT");
    return R_EXIT;
}

static t_resultado_instruccion _ejecutar_mov_in(char* tokens[], int n, t_contexto_cpu* ctx, t_ejecucion* ejec)
{
    if (n < 2) {
        log_warning(ejec->logger, "MOV_IN con operandos insuficientes");
        return R_CONTINUAR;
    }
    t_ms_conexion* ms = _ms_primero(ejec->lista_ms);
    if (ms == NULL) {
        log_error(ejec->logger, "MOV_IN: no hay Memory Sticks conectados");
        return _manejar_error_ejecucion(ejec, ctx);
    }

    void*   datos = NULL;
    uint32_t leido = 0;
    if (cpu_ms_leer(ms->socket, ctx->si, sizeof(uint32_t), &datos, &leido) != 0) {
        log_error(ejec->logger, "MOV_IN: error leyendo de MS");
        return _manejar_error_ejecucion(ejec, ctx);
    }
    if (leido < sizeof(uint32_t)) {
        log_error(ejec->logger, "MOV_IN: lectura incompleta (%u bytes)", leido);
        free(datos);
        return _manejar_error_ejecucion(ejec, ctx);
    }
    uint32_t valor;
    memcpy(&valor, datos, sizeof(uint32_t));
    free(datos);

    log_info(ejec->logger, "PID: %u - Acción: LEER - Dirección Física: %u - Valor: %u",
             ejec->pid, ctx->si, valor);

    if (_escribir_registro(tokens[1], ctx, valor) != 0) {
        log_error(ejec->logger, "MOV_IN: registro destino inválido '%s'", tokens[1]);
        return R_ERROR;
    }
    return R_CONTINUAR;
}

static t_resultado_instruccion _ejecutar_mov_out(char* tokens[], int n, t_contexto_cpu* ctx, t_ejecucion* ejec)
{
    if (n < 2) {
        log_warning(ejec->logger, "MOV_OUT con operandos insuficientes");
        return R_CONTINUAR;
    }
    t_ms_conexion* ms = _ms_primero(ejec->lista_ms);
    if (ms == NULL) {
        log_error(ejec->logger, "MOV_OUT: no hay Memory Sticks conectados");
        return _manejar_error_ejecucion(ejec, ctx);
    }

    uint32_t valor = _leer_registro(tokens[1], ctx);
    if (cpu_ms_escribir(ms->socket, ctx->di, sizeof(uint32_t), &valor) != 0) {
        log_error(ejec->logger, "MOV_OUT: error escribiendo en MS");
        return _manejar_error_ejecucion(ejec, ctx);
    }

    log_info(ejec->logger, "PID: %u - Acción: ESCRIBIR - Dirección Física: %u - Valor: %u",
             ejec->pid, ctx->di, valor);
    return R_CONTINUAR;
}

static t_resultado_instruccion _ejecutar_copy_mem(char* tokens[], int n, t_contexto_cpu* ctx, t_ejecucion* ejec)
{
    if (n < 2) {
        log_warning(ejec->logger, "COPY_MEM con operandos insuficientes");
        return R_CONTINUAR;
    }
    t_ms_conexion* ms = _ms_primero(ejec->lista_ms);
    if (ms == NULL) {
        log_error(ejec->logger, "COPY_MEM: no hay Memory Sticks conectados");
        return _manejar_error_ejecucion(ejec, ctx);
    }

    uint32_t tamanio = _leer_registro(tokens[1], ctx);
    if (tamanio == 0) return R_CONTINUAR;

    void*   datos = NULL;
    uint32_t leido = 0;
    if (cpu_ms_leer(ms->socket, ctx->si, tamanio, &datos, &leido) != 0) {
        log_error(ejec->logger, "COPY_MEM: error leyendo de MS");
        return _manejar_error_ejecucion(ejec, ctx);
    }
    if (leido > 0) {
        if (cpu_ms_escribir(ms->socket, ctx->di, leido, datos) != 0) {
            log_error(ejec->logger, "COPY_MEM: error escribiendo en MS");
            free(datos);
            return _manejar_error_ejecucion(ejec, ctx);
        }
    }
    free(datos);

    log_info(ejec->logger, "PID: %u - Acción: COPIAR - SI=%u DI=%u Tamaño=%u",
             ejec->pid, ctx->si, ctx->di, leido);
    return R_CONTINUAR;
}

// ============================================================================
// EXIT
// ============================================================================

static t_resultado_instruccion _manejar_exit(t_ejecucion* ejec, t_contexto_cpu* ctx)
{
    if (cpu_guardar_contexto(ejec->socket_km, ejec->pid, ctx) != 0) {
        log_error(ejec->logger, "EXIT: no se pudo guardar contexto");
        return R_ERROR;
    }
    if (cpu_devolver_proceso(ejec->socket_ks, ejec->pid, "EXIT") != 0) {
        log_error(ejec->logger, "EXIT: no se pudo devolver proceso a KS");
        return R_ERROR;
    }
    return R_EXIT;
}

// ============================================================================
// Syscalls
// El protocolo back-to-back (PROCESS_RETURNED("SYSCALL") + opcode de syscall)
// ya lo maneja cada cpu_syscall_* internamente vía _enviar_syscall_generica.
// Acá solo despacho al helper correspondiente y resuelvo operandos cuando
// los argumentos son registros en vez de literales.
// ============================================================================

static t_resultado_instruccion _manejar_syscall(char* tokens[], int n, t_contexto_cpu* ctx, t_ejecucion* ejec)
{
    const char* mnem = tokens[0];

    // MUTEX_CREATE, MUTEX_LOCK, MUTEX_UNLOCK
    if (strcmp(mnem, "MUTEX_CREATE") == 0 || strcmp(mnem, "MUTEX_LOCK") == 0 ||
        strcmp(mnem, "MUTEX_UNLOCK") == 0) {
        if (n < 2) {
            log_warning(ejec->logger, "%s sin nombre de mutex", mnem);
            return R_CONTINUAR;
        }
        int r;
        if (strcmp(mnem, "MUTEX_CREATE") == 0)
            r = cpu_syscall_mutex_create(ejec->socket_ks, ejec->pid, tokens[1]);
        else if (strcmp(mnem, "MUTEX_LOCK") == 0)
            r = cpu_syscall_mutex_lock(ejec->socket_ks, ejec->pid, tokens[1]);
        else
            r = cpu_syscall_mutex_unlock(ejec->socket_ks, ejec->pid, tokens[1]);
        if (r <= 0) {
            log_error(ejec->logger, "%s: error enviando syscall a KS", mnem);
            return R_ERROR;
        }
        return R_SYSCALL;
    }

    // MEM_ALLOC
    if (strcmp(mnem, "MEM_ALLOC") == 0) {
        if (n < 3) {
            log_warning(ejec->logger, "MEM_ALLOC con operandos insuficientes");
            return R_CONTINUAR;
        }
        uint32_t seg_id, tam;
        _resolver_operando(tokens[1], ctx, &seg_id);
        _resolver_operando(tokens[2], ctx, &tam);
        if (cpu_syscall_mem_alloc(ejec->socket_ks, ejec->pid, seg_id, tam) <= 0) {
            log_error(ejec->logger, "MEM_ALLOC: error enviando syscall a KS");
            return R_ERROR;
        }
        return R_SYSCALL;
    }

    // MEM_FREE
    if (strcmp(mnem, "MEM_FREE") == 0) {
        if (n < 2) {
            log_warning(ejec->logger, "MEM_FREE con operandos insuficientes");
            return R_CONTINUAR;
        }
        uint32_t seg_id;
        _resolver_operando(tokens[1], ctx, &seg_id);
        if (cpu_syscall_mem_free(ejec->socket_ks, ejec->pid, seg_id) <= 0) {
            log_error(ejec->logger, "MEM_FREE: error enviando syscall a KS");
            return R_ERROR;
        }
        return R_SYSCALL;
    }

    // SLEEP
    if (strcmp(mnem, "SLEEP") == 0) {
        if (n < 2) {
            log_warning(ejec->logger, "SLEEP sin tiempo");
            return R_CONTINUAR;
        }
        uint32_t tiempo;
        _resolver_operando(tokens[1], ctx, &tiempo);
        if (cpu_syscall_sleep(ejec->socket_ks, ejec->pid, tiempo) <= 0) {
            log_error(ejec->logger, "SLEEP: error enviando syscall a KS");
            return R_ERROR;
        }
        return R_SYSCALL;
    }

    // STDOUT
    if (strcmp(mnem, "STDOUT") == 0) {
        if (n < 3) {
            log_warning(ejec->logger, "STDOUT con operandos insuficientes");
            return R_CONTINUAR;
        }
        uint32_t dir_logica, tam;
        _resolver_operando(tokens[1], ctx, &dir_logica);
        _resolver_operando(tokens[2], ctx, &tam);
        if (cpu_syscall_stdout(ejec->socket_ks, ejec->pid, dir_logica, tam) <= 0) {
            log_error(ejec->logger, "STDOUT: error enviando syscall a KS");
            return R_ERROR;
        }
        return R_SYSCALL;
    }

    // STDIN
    if (strcmp(mnem, "STDIN") == 0) {
        if (n < 3) {
            log_warning(ejec->logger, "STDIN con operandos insuficientes");
            return R_CONTINUAR;
        }
        uint32_t dir_logica, tam;
        _resolver_operando(tokens[1], ctx, &dir_logica);
        _resolver_operando(tokens[2], ctx, &tam);
        if (cpu_syscall_stdin(ejec->socket_ks, ejec->pid, dir_logica, tam) <= 0) {
            log_error(ejec->logger, "STDIN: error enviando syscall a KS");
            return R_ERROR;
        }
        return R_SYSCALL;
    }

    // INIT_PROC
    if (strcmp(mnem, "INIT_PROC") == 0) {
        if (n < 3) {
            log_warning(ejec->logger, "INIT_PROC con operandos insuficientes");
            return R_CONTINUAR;
        }
        uint32_t prioridad;
        _resolver_operando(tokens[2], ctx, &prioridad);
        // El pid_hijo lo asignará KS; pasamos 0 como placeholder.
        if (cpu_syscall_init_proc(ejec->socket_ks, ejec->pid, 0, prioridad, tokens[1]) <= 0) {
            log_error(ejec->logger, "INIT_PROC: error enviando syscall a KS");
            return R_ERROR;
        }
        return R_SYSCALL;
    }

    log_warning(ejec->logger, "Syscall desconocida: '%s'", mnem);
    return R_CONTINUAR;
}

// ============================================================================
// Dispatcher
// ============================================================================

t_resultado_instruccion decodificar_y_ejecutar(
    char* instruccion,
    t_contexto_cpu* contexto,
    t_ejecucion* ejec)
{
    char* tokens[MAX_TOKENS];
    int n = _tokenizar(instruccion, tokens, MAX_TOKENS);

    if (n == 0) {
        return R_CONTINUAR;  // línea vacía: NOOP silencioso
    }

    log_info(ejec->logger, "## PID: %u - Ejecutando: %s", ejec->pid, instruccion);

    const char* mnem = tokens[0];

    if (strcmp(mnem, "NOOP")     == 0) return _ejecutar_noop();
    if (strcmp(mnem, "SET")      == 0) return _ejecutar_set(tokens, n, contexto, ejec->logger);
    if (strcmp(mnem, "SUM")      == 0) return _ejecutar_sum(tokens, n, contexto, ejec->logger);
    if (strcmp(mnem, "SUB")      == 0) return _ejecutar_sub(tokens, n, contexto, ejec->logger);
    if (strcmp(mnem, "JNZ")      == 0) return _ejecutar_jnz(tokens, n, contexto, ejec->logger);
    if (strcmp(mnem, "MOV_IN")   == 0) return _ejecutar_mov_in(tokens, n, contexto, ejec);
    if (strcmp(mnem, "MOV_OUT")  == 0) return _ejecutar_mov_out(tokens, n, contexto, ejec);
    if (strcmp(mnem, "COPY_MEM") == 0) return _ejecutar_copy_mem(tokens, n, contexto, ejec);
    if (strcmp(mnem, "EXIT")     == 0) return _manejar_exit(ejec, contexto);

    // Syscalls
    if (strcmp(mnem, "MUTEX_CREATE") == 0 || strcmp(mnem, "MUTEX_LOCK") == 0 ||
        strcmp(mnem, "MUTEX_UNLOCK") == 0 || strcmp(mnem, "MEM_ALLOC")   == 0 ||
        strcmp(mnem, "MEM_FREE")     == 0 || strcmp(mnem, "SLEEP")       == 0 ||
        strcmp(mnem, "STDOUT")       == 0 || strcmp(mnem, "STDIN")       == 0 ||
        strcmp(mnem, "INIT_PROC")    == 0) {
        return _manejar_syscall(tokens, n, contexto, ejec);
    }

    log_warning(ejec->logger, "Instrucción desconocida: '%s' (tratada como NOOP)", mnem);
    return R_CONTINUAR;
}
