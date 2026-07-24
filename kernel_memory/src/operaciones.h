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
    SEGMENTO_CREADO = 0,
    SIN_MEMORIA = 1,
    NECESITA_COMPACTACION = 2,
    ERROR_SEGMENTO = 3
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

// Bitmap para saber los bloques que estan ocupados en SWAP
t_bitarray* bitmap_swap;
void* bitmap_buffer;
uint32_t cantidad_total_bloques_swap;

void inicializar_bitmap_swap(uint32_t tamano_total_swap, uint32_t tamano_bloque);
void liberar_bloque_swap(int indice_bloque);
void* leer_bloque_de_swap(int nro_bloque);
int buscar_y_ocupar_bloque_libre_en_bitmap();
void destruir_bitmap_swap();


t_proceso_memoria* crear_proceso_memoria(int pid, const char* path_relativo);
bool registrar_proceso(int pid, const char* path_relativo);
bool existe_proceso(int pid);
void atender_creacion_proceso(int socket);
t_resultado_proceso suspender_proceso(int pid);

void finalizar_proceso_memoria(int pid);
bool _ordenar_huecos_por_base(void* a, void* b);
void consolidar_huecos_libres();
void liberar_segmento_fisico(t_segmento* seg);

t_proceso_memoria* buscar_proceso_por_pid(int pid);
void atender_creacion_segmento(int socket);
t_resultado_segmento crear_segmento(int pid, int id_segmento, uint32_t tamanio);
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