#include "main.h"
#include <commons/log.h>
#include <string.h>

extern t_log* logger;

#define SWAP_HEADER_SIZE sizeof(t_bloque_header)

//Abre/crea el archivo de swap, dimensiona con ftruncate, mapea con mmap y crea la tabla de bloques en memoria.
t_swap_state* swap_inicializar(t_config_swap* cfg)
{
    t_swap_state* st = malloc(sizeof(t_swap_state));
    if (st == NULL) {
        log_error(logger, "No se pudo alocar t_swap_state");
        return NULL;
    }

    st->tamanio_total    = (size_t) cfg->swap_file_size;
    st->block_size       = (size_t) cfg->block_size;

    if (st->block_size <= SWAP_HEADER_SIZE) {
        log_error(logger, "BLOCK_SIZE (%zu) debe ser mayor que SWAP_HEADER_SIZE (%zu)",
                  st->block_size, SWAP_HEADER_SIZE);
        free(st);
        return NULL;
    }

    if (st->tamanio_total % st->block_size != 0) {
        log_error(logger, "SWAP_FILE_SIZE (%zu) no es multiplo de BLOCK_SIZE (%zu)",
                  st->tamanio_total, st->block_size);
        free(st);
        return NULL;
    }

    st->cantidad_bloques = st->tamanio_total / st->block_size;
    st->bloques          = malloc(st->cantidad_bloques * sizeof(t_bloque_header));

    if (st->bloques == NULL) {
        log_error(logger, "No se pudo alocar tabla de bloques");
        free(st);
        return NULL;
    }

    int flags = O_RDWR | O_CREAT;
    st->fd = open(cfg->swap_file_path, flags, 0600);
    if (st->fd == -1) {
        log_error(logger, "No se pudo abrir/crear archivo de swap '%s'", cfg->swap_file_path);
        free(st->bloques);
        free(st);
        return NULL;
    }

    struct stat sb;
    if (fstat(st->fd, &sb) == -1) {
        log_error(logger, "fstat fallo en archivo de swap");
        close(st->fd);
        free(st->bloques);
        free(st);
        return NULL;
    }

    if ((size_t) sb.st_size != st->tamanio_total) {
        if (ftruncate(st->fd, (off_t) st->tamanio_total) == -1) {
            log_error(logger, "ftruncate fallo al dimensionar swap a %zu bytes", st->tamanio_total);
            close(st->fd);
            free(st->bloques);
            free(st);
            return NULL;
        }
    }

    st->map = mmap(NULL, st->tamanio_total, PROT_READ | PROT_WRITE, MAP_SHARED, st->fd, 0);
    if (st->map == MAP_FAILED) {
        log_error(logger, "mmap fallo en archivo de swap");
        close(st->fd);
        free(st->bloques);
        free(st);
        return NULL;
    }

    for (size_t i = 0; i < st->cantidad_bloques; i++) {
        st->bloques[i].pid     = 0;
        st->bloques[i].tamanio = 0;
    }

    log_info(logger, "Swap inicializado: %zu bloques de %zu bytes (total %zu bytes)",
             st->cantidad_bloques, st->block_size, st->tamanio_total);
    return st;
}

//Calcula el offset dentro del mmap donde empiezan los datos de un bloque (saltea el header de 8 bytes).
static size_t _offset_datos(size_t indice_bloque, size_t block_size)
{
    return indice_bloque * block_size + SWAP_HEADER_SIZE;
}

//First-Fit: asigna N bloques consecutivos al pid copiando los datos. Rollback si no hay espacio suficiente.
int swap_asignar_bloque(t_swap_state* st, uint32_t pid, uint32_t tamanio, void* datos)
{
    if (st == NULL || datos == NULL) return -1;
    if (tamanio == 0) return -1;

    size_t bytes_libres_por_bloque = st->block_size - SWAP_HEADER_SIZE;
    size_t bytes_restantes         = (size_t) tamanio;
    size_t datos_offset            = 0;

    int* indices_asignados = NULL;
    int  cantidad_indices  = 0;
    int  capacidad_indices  = 0;

    for (size_t i = 0; i < st->cantidad_bloques && bytes_restantes > 0; i++) {
        if (st->bloques[i].pid != 0) continue;

        if (cantidad_indices >= capacidad_indices) {
            capacidad_indices = capacidad_indices == 0 ? 4 : capacidad_indices * 2;
            indices_asignados = realloc(indices_asignados,
                                         capacidad_indices * sizeof(int));
            if (indices_asignados == NULL) {
                log_error(logger, "No se pudo realloc indices_asignados");
                for (int j = 0; j < cantidad_indices; j++) {
                    size_t idx = (size_t) indices_asignados[j];
                    st->bloques[idx].pid     = 0;
                    st->bloques[idx].tamanio = 0;
                }
                free(indices_asignados);
                return -1;
            }
        }
        indices_asignados[cantidad_indices++] = (int) i;

        size_t chunk = bytes_restantes < bytes_libres_por_bloque
                         ? bytes_restantes
                         : bytes_libres_por_bloque;
        size_t offset_datos_bloque = _offset_datos(i, st->block_size);

        memcpy((char*)st->map + offset_datos_bloque, (char*)datos + datos_offset, chunk);

        st->bloques[i].pid     = pid;
        st->bloques[i].tamanio = (uint32_t) chunk;
        datos_offset          += chunk;
        bytes_restantes       -= chunk;
    }

    if (bytes_restantes > 0) {
        log_warning(logger, "SWAP_SUSPEND: no hay espacio suficiente (restan %zu bytes)", bytes_restantes);
        for (int j = 0; j < cantidad_indices; j++) {
            size_t idx = (size_t) indices_asignados[j];
            st->bloques[idx].pid     = 0;
            st->bloques[idx].tamanio = 0;
        }
        free(indices_asignados);
        return -1;
    }

    free(indices_asignados);
    log_info(logger, "## (%u) - Proceso suspendido a swap (tamanio=%u, bloques=%d)",
             pid, tamanio, cantidad_indices);
    return 0;
}

//Marca como libres todos los bloques cuyo pid coincide. Retorna -1 si no encontro ninguno.
int swap_liberar_pid(t_swap_state* st, uint32_t pid)
{
    if (st == NULL) return -1;

    int liberados = 0;
    for (size_t i = 0; i < st->cantidad_bloques; i++) {
        if (st->bloques[i].pid == pid) {
            st->bloques[i].pid     = 0;
            st->bloques[i].tamanio = 0;
            liberados++;
        }
    }

    if (liberados == 0) {
        log_warning(logger, "## (%u) - SWAP_FREE: PID no encontrado en swap", pid);
        return -1;
    }

    log_info(logger, "## (%u) - Proceso removido de swap (%d bloques liberados)", pid, liberados);
    return 0;
}

//Lee y concatena los datos de todos los bloques del pid. Asigna *datos_out con malloc (caller hace free).
int swap_leer_pid(t_swap_state* st, uint32_t pid, void** datos_out, uint32_t* tamanio_out)
{
    if (st == NULL || datos_out == NULL || tamanio_out == NULL) return -1;

    uint32_t total_bytes = 0;
    for (size_t i = 0; i < st->cantidad_bloques; i++) {
        if (st->bloques[i].pid == pid) {
            total_bytes += st->bloques[i].tamanio;
        }
    }

    if (total_bytes == 0) {
        log_warning(logger, "## (%u) - SWAP_UNSUSPEND: PID no encontrado en swap", pid);
        return -1;
    }

    *datos_out = malloc(total_bytes);
    if (*datos_out == NULL) {
        log_error(logger, "No se pudo alocar buffer para lectura (%u bytes)", total_bytes);
        return -1;
    }

    uint32_t offset = 0;
    for (size_t i = 0; i < st->cantidad_bloques; i++) {
        if (st->bloques[i].pid == pid) {
            size_t offset_datos_bloque = _offset_datos(i, st->block_size);
            memcpy((char*)(*datos_out) + offset, (char*)st->map + offset_datos_bloque,
                   st->bloques[i].tamanio);
            offset += st->bloques[i].tamanio;
        }
    }

    *tamanio_out = total_bytes;
    log_info(logger, "## (%u) - Proceso restaurado de swap (tamanio=%u)", pid, total_bytes);
    return 0;
}

//Libera mmap, cierra fd y libera la struct t_swap_state.
void swap_destruir(t_swap_state* st)
{
    if (st == NULL) return;
    if (st->map != NULL && st->map != MAP_FAILED) munmap(st->map, st->tamanio_total);
    if (st->fd >= 0) close(st->fd);
    if (st->bloques != NULL) free(st->bloques);
    free(st);
}
