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
    SEGMENTO_CREADO,
    SIN_MEMORIA,
    NECESITA_COMPACTACION,
    ERROR_SEGMENTO,
    SEGMENTO_ELIMINADO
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

typedef enum {
    MEMORIA_LEIDA,
    MEMORIA_ESCRITA,
    ERROR_MEMORIA
} t_resultado_memoria;

t_proceso_memoria* crear_proceso_memoria(int pid, const char* path_relativo);
bool registrar_proceso(int pid, const char* path_relativo);
bool existe_proceso(int pid);
void atender_creacion_proceso(int socket);

t_proceso_memoria* buscar_proceso_por_pid(int pid);
void atender_creacion_segmento(int socket);
int crear_segmento(int pid, int id_segmento, uint32_t tamanio);
bool existe_segmento(t_proceso_memoria* proceso, int id_segmento);
t_hueco* seleccionar_hueco(uint32_t tamanio);
t_hueco* seleccionar_hueco_best_fit(uint32_t tamanio);
t_hueco* seleccionar_hueco_worst_fit(uint32_t tamanio);

void atender_eliminacion_segmento(int socket);
t_resultado_segmento eliminar_segmento(int pid,int id_segmento);
t_segmento* buscar_segmento_por_id(t_proceso_memoria* proceso,int id_segmento);

bool enviar_todo(int socket, const void* datos, size_t tamanio);
bool recibir_todo(int socket, void* destino, size_t tamanio);
bool segmento_tiene_menor_base(void* elemento_a, void* elemento_b);
t_memory_stick* buscar_memory_stick(uint32_t direccion_global);
bool leer_desde_memory_stick(t_memory_stick* stick,uint32_t direccion_local,uint32_t tamanio,void* destino);
bool escribir_en_memory_stick(t_memory_stick* stick,uint32_t direccion_local,uint32_t tamanio,const void* datos);
void* leer_memoria_global(uint32_t direccion_global,uint32_t tamanio);
bool escribir_memoria_global(uint32_t direccion_global,const void* datos,uint32_t tamanio);
bool mover_memoria_fisica(uint32_t base_origen,uint32_t base_destino,uint32_t tamanio);
bool mover_segmento(t_segmento* segmento,uint32_t nueva_base);
void actualizar_huecos_post_compactacion(uint32_t primera_base_libre);
bool compactar_memoria(void);

bool traducir_direccion_logica(int pid,uint32_t direccion_logica,uint32_t tamanio,uint32_t* direccion_fisica);
void atender_lectura_datos(int socket);
void atender_escritura_datos(int socket);

t_list* obtener_lista_instrucciones(char* path_relativo);
int mock_obtener_espacio_libre(void);
int mock_operacion_memoria(int pid, char* tipo_operacion, int direccion_fisica, int tamano);

#endif