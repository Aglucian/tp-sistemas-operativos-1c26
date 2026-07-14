#ifndef OPERACIONES_MEMORIA_H_
#define OPERACIONES_MEMORIA_H_

#include "utils/utilidades.h"

extern t_log* logger;
extern t_config* aConfig;

typedef struct {
    uint32_t pc;

    uint8_t ax;
    uint8_t bx;
    uint8_t cx;
    uint8_t dx;

    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;

    uint32_t si;
    uint32_t di;
} t_registros;

typedef struct {
    int pid;
    t_registros registros;
    t_list* tabla_segmentos;
} t_contexto_ejecucion;

typedef struct {
    int id_segmento;
    uint32_t base;
    uint32_t tamanio;
} t_segmento;

typedef enum {
    SEGMENTO_CREADO = 0,
    SIN_MEMORIA = 1,
    NECESITA_COMPACTACION = 2,
    ERROR_SEGMENTO = 3
} t_resultado_segmento;

typedef struct {
    int pid;
    char* path_instrucciones;
    t_list* instrucciones;
    t_contexto_ejecucion* contexto;
} t_proceso_memoria;

typedef struct {
    uint32_t base;
    uint32_t tamanio;
} t_hueco;

t_proceso_memoria* crear_proceso_memoria(int pid, const char* path_relativo);
bool registrar_proceso(int pid, const char* path_relativo);
bool existe_proceso(int pid);
void atender_creacion_proceso(int socket);

t_proceso_memoria* buscar_proceso_por_pid(int pid);
void atender_creacion_segmento(int socket);
int crear_segmento(int pid, int id_segmento, uint32_t tamanio);
bool existe_segmento(t_proceso_memoria* proceso, int id_segmento);
t_hueco* seleccionar_hueco(uint32_t tamanio);

t_list* obtener_lista_instrucciones(char* path_relativo);
int mock_obtener_espacio_libre(void);
int mock_operacion_memoria(int pid, char* tipo_operacion, int direccion_fisica, int tamano);
void mock_obtener_contexto(int32_t pid, int32_t registros_salida[4]);
int32_t mock_guardar_contexto(int32_t pid, int32_t registros[4]);
int32_t mock_escribir_memoria(int32_t pid, int32_t direccion_logica, int32_t tamanio);
int32_t mock_leer_memoria(int32_t pid, int32_t direccion_logica, int32_t tamanio, char** datos_salida);

#endif