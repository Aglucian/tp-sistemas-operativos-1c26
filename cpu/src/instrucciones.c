#include "instrucciones.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_TOKENS 6
#define MAX_INTENTOS_MS             5
#define MAX_CHUNKS_POR_OPERACION   8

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

static int _resolver_operando_old(const char* token, t_contexto_cpu* ctx, uint32_t* valor_out)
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

// Valida que el token sea un operando valido para SET/JNZ: literal numerico
// o nombre de registro (identificador que empieza con letra).
static int _es_operando_valido(const char* token)
{
    if (token == NULL || *token == '\0') return 0;
    if (_es_literal_numerico(token)) return 1;
    if (isalpha((unsigned char) token[0])) return 1;
    return 0;
}

// Resuelve el valor de un operando de SET/JNZ: si es literal, lo parsea;
// si es nombre de registro, lee su valor. El caller debe haber validado
// con _es_operando_valido antes.
static uint32_t _resolver_operando(const char* token, t_contexto_cpu* ctx)
{
    if (_es_literal_numerico(token)) {
        return (uint32_t) atoi(token);
    }
    return _leer_registro(token, ctx);
}

// ============================================================================
// Selección de Memory Stick (round-robin per-proceso)
// Cada llamada a esta función avanza el índice del proceso al siguiente MS.
// El llamador es responsable de reintentar si el MS elegido falla.
// ============================================================================

static t_ms_conexion* _ms_seleccionar_rr(t_ejecucion* ejec)
{
    if (ejec == NULL || ejec->lista_ms == NULL) return NULL;

    uint32_t cantidad = (uint32_t) list_size(ejec->lista_ms);
    if (cantidad == 0) return NULL;

    uint32_t idx = ejec->rr_indice_ms % cantidad;
    t_ms_conexion* ms = (t_ms_conexion*) list_get(ejec->lista_ms, idx);

    ejec->rr_indice_ms = (idx + 1) % cantidad;

    return ms;
}

// ============================================================================
// Spanning de MS (estrategia combinada A+B)
//
// Estrategia A: si el MS conoce su `base` y `tamanio`, dividir el bloque en
// N chunks que caen en N MS vecinos. Leer/escribir cada chunk y consolidar.
//
// Estrategia B: si no se puede dividir (e.g., base=0 y tamanio=0, o hay un
// gap entre MS), devolver error para que el caller lo traduzca a SEG_FAULT.
// ============================================================================

typedef struct {
    uint32_t dir_fisica;
    uint32_t tam;
    int      socket;
} t_ms_chunk;

static t_ms_conexion* _ms_para_direccion(t_list* lista_ms, uint32_t dir_fisica)
{
    if (lista_ms == NULL) return NULL;

    for (int i = 0; i < list_size(lista_ms); i++) {
        t_ms_conexion* ms = (t_ms_conexion*) list_get(lista_ms, i);
        if (ms->tamanio == 0) continue;
        if (dir_fisica >= ms->base && dir_fisica < ms->base + ms->tamanio) {
            return ms;
        }
    }
    return NULL;
}

static int _dividir_en_chunks(
    uint32_t dir_fisica,
    uint32_t tam,
    t_list* lista_ms,
    t_ms_chunk* chunks,
    int max_chunks)
{
    if (lista_ms == NULL || list_size(lista_ms) == 0) return 0;
    if (tam == 0) return 0;

    uint32_t restante = tam;
    uint32_t actual   = dir_fisica;
    int n_chunks = 0;

    while (restante > 0 && n_chunks < max_chunks) {
        t_ms_conexion* ms = _ms_para_direccion(lista_ms, actual);
        if (ms == NULL) return 0;

        uint32_t base    = ms->base;
        uint32_t limite  = base + ms->tamanio;
        uint32_t disp    = limite - actual;
        uint32_t chunk_tam = (restante <= disp) ? restante : disp;

        chunks[n_chunks].dir_fisica = actual;
        chunks[n_chunks].tam        = chunk_tam;
        chunks[n_chunks].socket     = ms->socket;
        n_chunks++;

        actual   += chunk_tam;
        restante -= chunk_tam;
    }

    return (restante == 0) ? n_chunks : 0;
}

static int _ms_leer(
    uint32_t dir_fisica,
    uint32_t tam,
    void** datos,
    uint32_t* leido,
    t_ejecucion* ejec)
{
    *datos  = NULL;
    *leido  = 0;

    t_ms_chunk chunks[MAX_CHUNKS_POR_OPERACION];
    int n = _dividir_en_chunks(dir_fisica, tam, ejec->lista_ms, chunks, MAX_CHUNKS_POR_OPERACION);
    if (n == 0) return -1;

    if (n == 1) {
        return cpu_ms_leer(chunks[0].socket, chunks[0].dir_fisica, chunks[0].tam, datos, leido);
    }

    *datos = malloc(tam);
    if (*datos == NULL) return -1;

    uint32_t offset = 0;
    for (int i = 0; i < n; i++) {
        void*  chunk_data     = NULL;
        uint32_t chunk_leido  = 0;
        if (cpu_ms_leer(chunks[i].socket, chunks[i].dir_fisica, chunks[i].tam, &chunk_data, &chunk_leido) != 0) {
            free(*datos);
            *datos = NULL;
            return -1;
        }
        memcpy((uint8_t*)*datos + offset, chunk_data, chunk_leido);
        offset += chunk_leido;
        free(chunk_data);
    }
    *leido = offset;
    return 0;
}

static int _ms_escribir(
    uint32_t dir_fisica,
    uint32_t tam,
    void* datos,
    t_ejecucion* ejec)
{
    t_ms_chunk chunks[MAX_CHUNKS_POR_OPERACION];
    int n = _dividir_en_chunks(dir_fisica, tam, ejec->lista_ms, chunks, MAX_CHUNKS_POR_OPERACION);
    if (n == 0) return -1;

    if (n == 1) {
        return cpu_ms_escribir(chunks[0].socket, chunks[0].dir_fisica, chunks[0].tam, datos);
    }

    uint32_t offset = 0;
    for (int i = 0; i < n; i++) {
        if (cpu_ms_escribir(chunks[i].socket, chunks[i].dir_fisica, chunks[i].tam,
                            (uint8_t*)datos + offset) != 0) {
            return -1;
        }
        offset += chunks[i].tam;
    }
    return 0;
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
    if (!_es_operando_valido(tokens[2])) {
        log_warning(logger, "SET espera literal numérico o registro, recibí '%s'", tokens[2]);
        return R_CONTINUAR;
    }

    // SET PC solo acepta literal numérico (no se permite SET PC <registro>).
    if (strcmp(tokens[1], "PC") == 0) {
        if (!_es_literal_numerico(tokens[2])) {
            log_warning(logger, "SET PC solo acepta literal numérico, recibí '%s'", tokens[2]);
            return R_CONTINUAR;
        }
        ctx->pc = (uint32_t) atoi(tokens[2]);
        return R_JUMP;
    }

    uint32_t valor = _resolver_operando(tokens[2], ctx);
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
    if (!_es_operando_valido(tokens[2])) {
        log_warning(logger, "JNZ espera literal numérico o registro, recibí '%s'", tokens[2]);
        return R_CONTINUAR;
    }
    uint32_t valor_reg = _leer_registro(tokens[1], ctx);
    if (valor_reg != 0) {
        ctx->pc = _resolver_operando(tokens[2], ctx);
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

static t_resultado_instruccion _manejar_seg_fault(
    t_ejecucion* ejec, t_contexto_cpu* ctx)
{
    cpu_guardar_contexto(ejec->socket_km, ejec->pid, ctx);
    cpu_devolver_proceso(ejec->socket_ks, ejec->pid, "SEG_FAULT");
    return R_EXIT;
}

static uint32_t _traducir_dir_logica(
    uint32_t dir_logica,
    t_segmento* tabla,
    uint32_t cantidad,
    uint32_t segment_max_size,
    int* seg_fault)
{
    *seg_fault = 0;

    if (segment_max_size == 0) {
        *seg_fault = 1;
        return 0;
    }

    uint32_t num_segmento    = dir_logica / segment_max_size;
    uint32_t desplazamiento = dir_logica % segment_max_size;

    if (tabla == NULL || num_segmento >= cantidad) {
        *seg_fault = 1;
        return 0;
    }

    t_segmento* seg = &tabla[num_segmento];
    if (desplazamiento >= seg->tamanio) {
        *seg_fault = 1;
        return 0;
    }

    return seg->base + desplazamiento;
}

static int _validar_bloque_en_segmento(
    uint32_t dir_logica,
    uint32_t tam_bloque,
    t_segmento* tabla,
    uint32_t cantidad,
    uint32_t segment_max_size)
{
    int seg_fault = 0;
    uint32_t dir_fisica = _traducir_dir_logica(dir_logica, tabla, cantidad, segment_max_size, &seg_fault);
    (void) dir_fisica;

    if (seg_fault) return 0;

    if (segment_max_size == 0) return 0;

    uint32_t num_segmento    = dir_logica / segment_max_size;
    uint32_t desplazamiento = dir_logica % segment_max_size;
    t_segmento* seg = &tabla[num_segmento];

    return (desplazamiento + tam_bloque) <= seg->tamanio;
}

static t_resultado_instruccion _ejecutar_mov_in(char* tokens[], int n, t_contexto_cpu* ctx, t_ejecucion* ejec)
{
    if (n < 2) {
        log_warning(ejec->logger, "MOV_IN con operandos insuficientes");
        return R_CONTINUAR;
    }
    t_ms_conexion* ms = _ms_seleccionar_rr(ejec);
    if (ms == NULL) {
        log_error(ejec->logger, "MOV_IN: no hay Memory Sticks conectados");
        return _manejar_error_ejecucion(ejec, ctx);
    }

    int seg_fault = 0;
    uint32_t dir_fisica = _traducir_dir_logica(
        ctx->si,
        ejec->tabla_segmentos,
        ejec->cantidad_segmentos,
        ejec->segment_max_size,
        &seg_fault);

    if (seg_fault) {
        log_error(ejec->logger,
                  "MOV_IN: SEG_FAULT en dir_logica=%u (PID=%u, segmento no existe o fuera de rango)",
                  ctx->si, ejec->pid);
        return _manejar_seg_fault(ejec, ctx);
    }

    if (!_validar_bloque_en_segmento(
            ctx->si, sizeof(uint32_t),
            ejec->tabla_segmentos, ejec->cantidad_segmentos, ejec->segment_max_size)) {
        log_error(ejec->logger,
                  "MOV_IN: SEG_FAULT en dir_logica=%u tam=4 (PID=%u, lectura cruza limite del segmento)",
                  ctx->si, ejec->pid);
        return _manejar_seg_fault(ejec, ctx);
    }

    void*   datos = NULL;
    uint32_t leido = 0;
    int resultado = _ms_leer(dir_fisica, sizeof(uint32_t), &datos, &leido, ejec);

    int intentos = 0;
    while (resultado != 0 && intentos < MAX_INTENTOS_MS) {
        log_warning(ejec->logger,
                    "MOV_IN: fallo en MS (intento %d/%d), probando siguiente",
                    intentos + 1, MAX_INTENTOS_MS);
        ms = _ms_seleccionar_rr(ejec);
        if (ms == NULL) break;
        free(datos);
        datos = NULL;
        leido = 0;
        resultado = _ms_leer(dir_fisica, sizeof(uint32_t), &datos, &leido, ejec);
        intentos++;
    }

    if (resultado != 0) {
        log_error(ejec->logger,
                  "MOV_IN: no se pudo leer (¿spanning imposible o MS lleno?) tras %d intentos",
                  MAX_INTENTOS_MS);
        free(datos);
        return _manejar_seg_fault(ejec, ctx);
    }
    if (leido < sizeof(uint32_t)) {
        log_error(ejec->logger, "MOV_IN: lectura incompleta (%u bytes)", leido);
        free(datos);
        return _manejar_error_ejecucion(ejec, ctx);
    }
    uint32_t valor;
    memcpy(&valor, datos, sizeof(uint32_t));
    free(datos);

    log_info(ejec->logger, "PID: %u - Acción: LEER - Dir. Lógica: %u - Dir. Física: %u - Valor: %u",
             ejec->pid, ctx->si, dir_fisica, valor);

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
    t_ms_conexion* ms = _ms_seleccionar_rr(ejec);
    if (ms == NULL) {
        log_error(ejec->logger, "MOV_OUT: no hay Memory Sticks conectados");
        return _manejar_error_ejecucion(ejec, ctx);
    }

    int seg_fault = 0;
    uint32_t dir_fisica = _traducir_dir_logica(
        ctx->di,
        ejec->tabla_segmentos,
        ejec->cantidad_segmentos,
        ejec->segment_max_size,
        &seg_fault);

    if (seg_fault) {
        log_error(ejec->logger,
                  "MOV_OUT: SEG_FAULT en dir_logica=%u (PID=%u, segmento no existe o fuera de rango)",
                  ctx->di, ejec->pid);
        return _manejar_seg_fault(ejec, ctx);
    }

    if (!_validar_bloque_en_segmento(
            ctx->di, sizeof(uint32_t),
            ejec->tabla_segmentos, ejec->cantidad_segmentos, ejec->segment_max_size)) {
        log_error(ejec->logger,
                  "MOV_OUT: SEG_FAULT en dir_logica=%u tam=4 (PID=%u, escritura cruza limite del segmento)",
                  ctx->di, ejec->pid);
        return _manejar_seg_fault(ejec, ctx);
    }

    uint32_t valor = _leer_registro(tokens[1], ctx);

    int resultado = _ms_escribir(dir_fisica, sizeof(uint32_t), &valor, ejec);

    int intentos = 0;
    while (resultado != 0 && intentos < MAX_INTENTOS_MS) {
        log_warning(ejec->logger,
                    "MOV_OUT: fallo en MS (intento %d/%d), probando siguiente",
                    intentos + 1, MAX_INTENTOS_MS);
        ms = _ms_seleccionar_rr(ejec);
        if (ms == NULL) break;
        resultado = _ms_escribir(dir_fisica, sizeof(uint32_t), &valor, ejec);
        intentos++;
    }

    if (resultado != 0) {
        log_error(ejec->logger,
                  "MOV_OUT: no se pudo escribir (¿spanning imposible o MS lleno?) tras %d intentos",
                  MAX_INTENTOS_MS);
        return _manejar_seg_fault(ejec, ctx);
    }

    log_info(ejec->logger, "PID: %u - Acción: ESCRIBIR - Dir. Lógica: %u - Dir. Física: %u - Valor: %u",
             ejec->pid, ctx->di, dir_fisica, valor);
    return R_CONTINUAR;
}

static t_resultado_instruccion _ejecutar_copy_mem(char* tokens[], int n, t_contexto_cpu* ctx, t_ejecucion* ejec)
{
    if (n < 2) {
        log_warning(ejec->logger, "COPY_MEM con operandos insuficientes");
        return R_CONTINUAR;
    }
    t_ms_conexion* ms = _ms_seleccionar_rr(ejec);
    if (ms == NULL) {
        log_error(ejec->logger, "COPY_MEM: no hay Memory Sticks conectados");
        return _manejar_error_ejecucion(ejec, ctx);
    }

    uint32_t tamanio = _leer_registro(tokens[1], ctx);
    if (tamanio == 0) return R_CONTINUAR;

    int seg_fault_si = 0;
    int seg_fault_di = 0;
    uint32_t dir_fisica_si = _traducir_dir_logica(
        ctx->si,
        ejec->tabla_segmentos,
        ejec->cantidad_segmentos,
        ejec->segment_max_size,
        &seg_fault_si);
    uint32_t dir_fisica_di = _traducir_dir_logica(
        ctx->di,
        ejec->tabla_segmentos,
        ejec->cantidad_segmentos,
        ejec->segment_max_size,
        &seg_fault_di);

    if (seg_fault_si) {
        log_error(ejec->logger,
                  "COPY_MEM: SEG_FAULT en dir_logica SI=%u (PID=%u, segmento no existe o fuera de rango)",
                  ctx->si, ejec->pid);
        return _manejar_seg_fault(ejec, ctx);
    }
    if (seg_fault_di) {
        log_error(ejec->logger,
                  "COPY_MEM: SEG_FAULT en dir_logica DI=%u (PID=%u, segmento no existe o fuera de rango)",
                  ctx->di, ejec->pid);
        return _manejar_seg_fault(ejec, ctx);
    }

    if (!_validar_bloque_en_segmento(
            ctx->si, tamanio,
            ejec->tabla_segmentos, ejec->cantidad_segmentos, ejec->segment_max_size)) {
        log_error(ejec->logger,
                  "COPY_MEM: SEG_FAULT en dir_logica SI=%u tam=%u (PID=%u, lectura cruza limite del segmento)",
                  ctx->si, tamanio, ejec->pid);
        return _manejar_seg_fault(ejec, ctx);
    }
    if (!_validar_bloque_en_segmento(
            ctx->di, tamanio,
            ejec->tabla_segmentos, ejec->cantidad_segmentos, ejec->segment_max_size)) {
        log_error(ejec->logger,
                  "COPY_MEM: SEG_FAULT en dir_logica DI=%u tam=%u (PID=%u, escritura cruza limite del segmento)",
                  ctx->di, tamanio, ejec->pid);
        return _manejar_seg_fault(ejec, ctx);
    }

    void*   datos = NULL;
    uint32_t leido = 0;
    int resultado = _ms_leer(dir_fisica_si, tamanio, &datos, &leido, ejec);

    int intentos = 0;
    while (resultado != 0 && intentos < MAX_INTENTOS_MS) {
        log_warning(ejec->logger,
                    "COPY_MEM: fallo en read de MS (intento %d/%d), probando siguiente",
                    intentos + 1, MAX_INTENTOS_MS);
        ms = _ms_seleccionar_rr(ejec);
        if (ms == NULL) break;
        free(datos);
        datos = NULL;
        leido = 0;
        resultado = _ms_leer(dir_fisica_si, tamanio, &datos, &leido, ejec);
        intentos++;
    }

    if (resultado != 0) {
        log_error(ejec->logger,
                  "COPY_MEM: no se pudo leer (¿spanning imposible?) tras %d intentos",
                  MAX_INTENTOS_MS);
        free(datos);
        return _manejar_seg_fault(ejec, ctx);
    }
    if (leido > 0) {
        resultado = _ms_escribir(dir_fisica_di, leido, datos, ejec);

        intentos = 0;
        while (resultado != 0 && intentos < MAX_INTENTOS_MS) {
            log_warning(ejec->logger,
                        "COPY_MEM: fallo en write de MS (intento %d/%d), probando siguiente",
                        intentos + 1, MAX_INTENTOS_MS);
            ms = _ms_seleccionar_rr(ejec);
            if (ms == NULL) break;
            resultado = _ms_escribir(dir_fisica_di, leido, datos, ejec);
            intentos++;
        }
        if (resultado != 0) {
            log_error(ejec->logger,
                      "COPY_MEM: no se pudo escribir (¿spanning imposible?) tras %d intentos",
                      MAX_INTENTOS_MS);
            free(datos);
            return _manejar_seg_fault(ejec, ctx);
        }
    }
    free(datos);

    log_info(ejec->logger, "PID: %u - Acción: COPIAR - SI=%u (fisica=%u) DI=%u (fisica=%u) Tamaño=%u",
             ejec->pid, ctx->si, dir_fisica_si, ctx->di, dir_fisica_di, leido);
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

    if (strcmp(mnem, "INIT_PROC") == 0) {
        log_info(ejec->logger, "## PID: %u - PC antes de ejecutar INIT_PROC: %u", ejec->pid, ctx->pc);
    }

    if (cpu_guardar_contexto(ejec->socket_km, ejec->pid, ctx) != 0) {
        log_error(ejec->logger, "%s: no se pudo guardar el contexto antes de la syscall", mnem);
        return R_ERROR;
    }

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
        _resolver_operando_old(tokens[1], ctx, &seg_id);
        _resolver_operando_old(tokens[2], ctx, &tam);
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
        _resolver_operando_old(tokens[1], ctx, &seg_id);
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
        _resolver_operando_old(tokens[1], ctx, &tiempo);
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
        _resolver_operando_old(tokens[1], ctx, &dir_logica);
        _resolver_operando_old(tokens[2], ctx, &tam);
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
        _resolver_operando_old(tokens[1], ctx, &dir_logica);
        _resolver_operando_old(tokens[2], ctx, &tam);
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
        _resolver_operando_old(tokens[2], ctx, &prioridad);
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
