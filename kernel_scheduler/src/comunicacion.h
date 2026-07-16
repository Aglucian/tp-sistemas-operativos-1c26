#ifndef COMUNICACION_H_
#define COMUNICACION_H_

#include <stdint.h>
#include <utils/comunicacion_utils.h>
#include <planificacion.h>

//CPUS

#define MAX_CPU_ID_LEN 32

typedef struct {
    char cpu_id[MAX_CPU_ID_LEN];
} __attribute__((packed)) t_cpu_identificacion;

#define MAX_IO_TYPE_LEN 16

typedef struct {
    char tipo[MAX_IO_TYPE_LEN];   // "STDIN", "STDOUT" o "SLEEP"
} __attribute__((packed)) t_io_identificacion;

#define OPCODE_EXECUTE_PROCESS 0x0201

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_ejecutar_proceso;

#define OPCODE_INTERRUPT 0x0202

typedef enum {
    INTERRUPT_QUANTUM      = 0,
    INTERRUPT_PREEMPTION   = 1,
    INTERRUPT_COMPACTATION = 2
} t_tipo_interrupcion;

typedef struct {
    uint32_t tipo;
} __attribute__((packed)) t_interrupcion;

#define OPCODE_PROCESS_RETURNED  0x0203
#define MAX_MOTIVO_LEN           32

typedef struct {
    uint32_t pid;
    char     motivo[MAX_MOTIVO_LEN];
} __attribute__((packed)) t_proceso_devuelto;

#define OPCODE_WAIT_PROCESS 0x0204

typedef struct {
    char    id[MAX_CPU_ID_LEN];
    int     socket;
    t_pcb*  proceso_ejecutando;
} t_cpu;

// Kernel Memory

#define OPCODE_CREATE_PROCESS    0x0101

typedef struct {
    uint32_t pid;
    uint32_t prioridad;
    uint32_t path_length;
    char     path[];
} __attribute__((packed)) t_crear_proceso;

#define OPCODE_CREATE_SEGMENT    0x0102

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_crear_segmento;

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_compact_required;

#define OPCODE_DELETE_SEGMENT    0x0103

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
} __attribute__((packed)) t_eliminar_segmento;

#define OPCODE_SUSPEND_PROCESS   0x0104

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_suspender_proceso;

#define OPCODE_UNSUSPEND_PROCESS 0x0105

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_dessuspender_proceso;

#define OPCODE_UNSUSPEND_RESULT  0x0106

typedef struct {
    uint32_t pid;
    uint8_t  exito;
} __attribute__((packed)) t_dessuspender_resultado;

#define OPCODE_FINISH_PROCESS    0x0107

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_finalizar_proceso;

#define OPCODE_READ_MEMORY       0x0108

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_leer_memoria;

#define OPCODE_READ_MEMORY_RSP   0x0109

typedef struct {
    uint32_t tamanio;
    uint8_t  datos[];
} __attribute__((packed)) t_leer_memoria_respuesta;

#define OPCODE_WRITE_MEMORY      0x010A

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_escribir_memoria;

#define OPCODE_COMPACT_REQUIRED  0x010B
#define OPCODE_COMPACT_ACK       0x010C
#define OPCODE_COMPACT_FINISHED  0x010D
#define OPCODE_MEMORY_CORRUPTED  0x010E
#define OPCODE_NEW_MS_AVAILABLE  0x010F

extern t_list* cpus;
extern int conexion_kernel_memory;
extern pthread_mutex_t mutex_cpus;
extern pthread_mutex_t mutex_kernel_memory;

void* servidor_cpu(void* arg);
void* manejar_cpu(void* arg);
t_cpu* asignar_cpu_libre(t_pcb* proceso);

#endif