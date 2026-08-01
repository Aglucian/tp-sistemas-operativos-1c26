#ifndef OPERACIONES_MEMORIA_H_
#define OPERACIONES_MEMORIA_H_

#include "utils/utilidades.h" //Utils general
#include <utils.h> // Utils kernel memory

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
    t_list* tabla_segmentos; // Segmentos ready/suspendido?
} t_contexto_ejecucion;

typedef struct {
    int id_segmento;
    uint32_t base;
    uint32_t tamanio;
} t_segmento;

typedef struct {
    int id_segmento;
    uint32_t tamanio;
    t_list* bloques_swap_asignados;
} t_segmento_suspendido;

typedef enum {
    SEGMENTO_CREADO,
    SIN_MEMORIA,
    NECESITA_COMPACTACION,
    ERROR_SEGMENTO,
    SEGMENTO_ELIMINADO
} t_resultado_segmento;

typedef enum{
    PROCESO_SUSPENDIDO = 4,
    PROCESO_DES_SUSPENDIDO = 5
}t_resultado_proceso;

typedef enum{
  LEER_BLOQUE = 6  
}t_operacion_bloq;

typedef struct {
    int pid;
    char* path_instrucciones;
    t_list* instrucciones;
    t_contexto_ejecucion* contexto;
    bool suspendido;
} t_proceso_memoria;

typedef struct {
    uint32_t base;
    uint32_t tamanio;
} t_hueco;

typedef struct {
    char cpu_id[32];
} __attribute__((packed)) t_identificacion_cpu;

typedef struct {
    uint32_t pid;
    uint32_t program_counter;
} __attribute__((packed)) t_fetch_cpu;

typedef enum {
    MEMORIA_LEIDA,
    MEMORIA_ESCRITA,
    ERROR_MEMORIA
} t_resultado_memoria;

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_free_request;

typedef struct {
    uint32_t pid;
    uint8_t exito;
} __attribute__((packed)) t_free_ack;

_Static_assert(sizeof(t_free_request) == 4,
    "t_free_request debe ocupar exactamente 4 bytes");
_Static_assert(sizeof(t_free_ack) == 5,
    "t_free_ack debe ocupar exactamente 5 bytes");

// Bitmap para saber los bloques que estan ocupados en SWAP
extern t_bitarray* bitmap_swap;
extern void* bitmap_buffer;
extern uint32_t cantidad_total_bloques_swap;

void inicializar_bitmap_swap(uint32_t tamano_total_swap, uint32_t tamano_bloque);
void liberar_bloque_swap(int indice_bloque);
bool escribir_bloque_en_swap(uint32_t numero_bloque, const void* datos, uint32_t tamanio);
void* leer_bloque_de_swap(int pid, uint32_t* tamanio_recuperado);
bool liberar_proceso_en_swap(uint32_t pid);
int buscar_y_ocupar_bloque_libre_en_bitmap();
void destruir_bitmap_swap();


t_proceso_memoria* crear_proceso_memoria(int pid, const char* path_relativo);
bool registrar_proceso(int pid, const char* path_relativo);
bool existe_proceso(int pid);
void atender_creacion_proceso(const void* payload, uint32_t payload_size, int socket);
t_resultado_proceso suspender_proceso(int pid);
t_resultado_proceso des_suspender_proceso(int pid);

void finalizar_proceso_memoria(int pid);
void liberar_segmentos_proceso(t_proceso_memoria* proceso);
bool _ordenar_huecos_por_base(void* a, void* b);
void consolidar_huecos_libres();
void liberar_segmento_fisico(t_segmento* seg);

t_proceso_memoria* buscar_proceso_por_pid(int pid);
void atender_creacion_segmento(const void* payload, uint32_t payload_size, int socket);
t_resultado_segmento crear_segmento(int pid, int id_segmento, uint32_t tamanio);
bool asignar_segmento(t_proceso_memoria* proceso, int id_segmento, uint32_t tamanio, t_hueco* hueco);
uint32_t obtener_espacio_libre_total(void);
bool existe_segmento(t_proceso_memoria* proceso, int id_segmento);
t_hueco* seleccionar_hueco(uint32_t tamanio);
t_hueco* seleccionar_hueco_best_fit(uint32_t tamanio);
t_hueco* seleccionar_hueco_worst_fit(uint32_t tamanio);
void actualizar_espacio_hueco(t_hueco* hueco, uint32_t tamanio_ocupado); // Faltaba agregar firma acá

void atender_eliminacion_segmento(const void* payload, uint32_t payload_size, int socket);
t_resultado_segmento eliminar_segmento(int pid,int id_segmento);
t_segmento* buscar_segmento_por_id(t_proceso_memoria* proceso,int id_segmento);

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
void atender_lectura_datos(const void* payload, uint32_t payload_size, int socket);
void atender_escritura_datos(const void* payload, uint32_t payload_size, int socket);

void atender_suspension_proceso(const void* payload, uint32_t payload_size, int socket);
void atender_desuspension_proceso(const void* payload, uint32_t payload_size, int socket);
void atender_finalizacion_proceso(const void* payload, uint32_t payload_size, int socket);

t_list* obtener_lista_instrucciones(char* path_relativo);
bool atender_fetch_instruccion(int socket_cpu,const void* payload,uint32_t payload_size);
bool atender_solicitud_contexto(int socket_cpu,const void* payload,uint32_t payload_size);
bool atender_guardado_contexto(int socket_cpu,const void* payload,uint32_t payload_size);
bool atender_solicitud_tabla_segmentos(int socket_cpu,const void* payload,uint32_t payload_size);

#endif
