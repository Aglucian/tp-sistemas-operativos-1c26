#ifndef INSTRUCCIONES_H_
#define INSTRUCCIONES_H_

#include <stdint.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include "comunicacion.h"

typedef enum {
    R_CONTINUAR,
    R_SYSCALL,
    R_EXIT,
    R_ERROR,
    R_JUMP
} t_resultado_instruccion;

typedef struct {
    int         socket_ks;
    int         socket_km;
    uint32_t    pid;
    t_log*      logger;
    t_list*     lista_ms;
    t_segmento* tabla_segmentos;
    uint32_t    cantidad_segmentos;
    uint32_t    segment_max_size;
    uint32_t    rr_indice_ms;
} t_ejecucion;

t_resultado_instruccion decodificar_y_ejecutar(
    char* instruccion,
    t_contexto_cpu* contexto,
    t_ejecucion* ejec
);

#endif /* INSTRUCCIONES_H_ */
