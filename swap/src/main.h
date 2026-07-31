#ifndef SWAP_H_
#define SWAP_H_

#include <stdint.h>
#include <stdbool.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <utils/hello.h>
#include <utils/herramientas.h>
#include <utils/comunicacion_utils.h>
#include <commons/log.h>
#include <commons/config.h>

typedef struct
{
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    int   swap_file_size;
    int   block_size;
    char* log_level;
    char* swap_file_path;
} t_config_swap;

t_config_swap cargar_configuracion(t_config*);

typedef struct {
    uint32_t pid;
    uint32_t tamanio;
} __attribute__((packed)) t_bloque_header;

typedef struct {
    int        fd;
    void*      map;
    size_t     tamanio_total;
    size_t     block_size;
    size_t     cantidad_bloques;
    t_bloque_header* bloques;
} t_swap_state;

t_swap_state* swap_inicializar(t_config_swap* cfg);
int  swap_asignar_bloque(t_swap_state* st, uint32_t pid, uint32_t tamanio, void* datos);
int  swap_liberar_pid(t_swap_state* st, uint32_t pid);
int  swap_leer_pid(t_swap_state* st, uint32_t pid, void** datos_out, uint32_t* tamanio_out);
void swap_destruir(t_swap_state* st);

void swap_atender_suspend(int socket_km, uint32_t pid, uint32_t tamanio, void* datos);
void swap_atender_unsuspend(int socket_km, uint32_t pid);
void swap_atender_free(int socket_km, uint32_t pid);
void* swap_loop_servicio(void* arg);

#endif /* SWAP_H_ */
