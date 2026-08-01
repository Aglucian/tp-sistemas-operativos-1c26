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
    char tipo[MAX_IO_TYPE_LEN];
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

typedef struct {
    t_cpu* cpu;
    t_pcb* proceso;
} t_args_quantum;

// Kernel Memory

#define OPCODE_CREATE_PROCESS    0x0101
#define OPCODE_CREATE_SEGMENT    0x0102
#define OPCODE_DELETE_SEGMENT    0x0103
#define OPCODE_SUSPEND_PROCESS   0x0104
#define OPCODE_UNSUSPEND_PROCESS 0x0105
#define OPCODE_UNSUSPEND_RESULT  0x0106
#define OPCODE_FINISH_PROCESS    0x0107
#define OPCODE_READ_MEMORY       0x0108
#define OPCODE_READ_MEMORY_RSP   0x0109
#define OPCODE_WRITE_MEMORY      0x010A
#define OPCODE_COMPACT_REQUIRED  0x010B
#define OPCODE_COMPACT_ACK       0x010C
#define OPCODE_COMPACT_FINISHED  0x010D
#define OPCODE_MEMORY_CORRUPTED  0x010E
#define OPCODE_NEW_MS_AVAILABLE  0x010F

typedef struct {
    uint32_t pid;
    uint32_t prioridad;
    uint32_t path_length;
    char     path[];
} __attribute__((packed)) t_crear_proceso;

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_crear_segmento;
/*
typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_compact_required;
*/
typedef struct {
    uint32_t pid;
    uint32_t segment_id;
} __attribute__((packed)) t_eliminar_segmento;

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_suspender_proceso;

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_dessuspender_proceso;
/*
typedef struct {
    uint32_t pid;
    uint8_t  exito;
} __attribute__((packed)) t_dessuspender_resultado;
*/
typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_finalizar_proceso;

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_leer_memoria;

typedef struct {
    uint32_t tamanio;
    uint8_t  datos[];
} __attribute__((packed)) t_leer_memoria_respuesta;

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
    uint8_t  datos[];
} __attribute__((packed)) t_escribir_memoria;

typedef struct {
    uint32_t opcode;
    void*    payload;
    uint32_t tamanio;
} t_respuesta_memoria;

// IO

#define OPCODE_IO_STDIN          0x0701
#define OPCODE_IO_STDIN_RSP      0x0702
#define OPCODE_IO_STDOUT         0x0703
#define OPCODE_IO_SLEEP          0x0704

typedef struct {
    uint32_t pid;
    uint32_t tamanio_a_leer;
} __attribute__((packed)) t_io_stdin;

typedef struct {
    uint32_t tamanio_leido;
    uint8_t  datos[];
} __attribute__((packed)) t_io_stdin_respuesta;

typedef struct {
    uint32_t pid;
    uint32_t tamanio;
    uint8_t  datos[];
} __attribute__((packed)) t_io_stdout;

typedef struct {
    uint32_t pid;
    uint32_t tiempo_ms;
} __attribute__((packed)) t_io_sleep;

typedef struct {
    t_pcb*   proceso;
    char     tipo[MAX_IO_TYPE_LEN];
    uint32_t opcode;
    void*    payload;
    uint32_t payload_size;
    uint32_t direccion_stdin;
} t_pedido_io;

typedef struct {
    char tipo[MAX_IO_TYPE_LEN];
    int socket;
    bool ocupada;
    t_pcb* proceso_actual;
    uint32_t direccion_stdin;
} t_io;


// Syscalls

#define OPCODE_SYSCALL_MUTEX_CREATE  0x0801
#define OPCODE_SYSCALL_MUTEX_LOCK    0x0802
#define OPCODE_SYSCALL_MUTEX_UNLOCK  0x0803
#define OPCODE_SYSCALL_MEM_ALLOC     0x0804
#define OPCODE_SYSCALL_MEM_FREE      0x0805
#define OPCODE_SYSCALL_SLEEP         0x0806
#define OPCODE_SYSCALL_STDOUT        0x0807
#define OPCODE_SYSCALL_STDIN         0x0808
#define OPCODE_SYSCALL_INIT_PROC     0x0809
#define OPCODE_SYSCALL_EXIT          0x080A

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[];
} __attribute__((packed)) t_syscall_mutex_create;

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[];
} __attribute__((packed)) t_syscall_mutex_lock;

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[];
} __attribute__((packed)) t_syscall_mutex_unlock;

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_mem_alloc;

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
} __attribute__((packed)) t_syscall_mem_free;

typedef struct {
    uint32_t pid;
    uint32_t tiempo_ms;
} __attribute__((packed)) t_syscall_sleep;

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_stdout;

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_stdin;

typedef struct {
    uint32_t pid_hijo;
    uint32_t prioridad;
    uint32_t path_length;
    char     path[];
} __attribute__((packed)) t_syscall_init_proc;

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_syscall_exit;

extern t_list* cpus;
extern t_list* ios;
extern t_list* cola_block;
extern t_list* cola_espera_io;
extern int conexion_kernel_memory;
extern pthread_mutex_t mutex_cpus;
extern pthread_mutex_t mutex_ios;
extern pthread_mutex_t mutex_kernel_memory;
extern pthread_mutex_t mutex_cola_block;
extern pthread_mutex_t mutex_cola_espera_io;
extern pthread_mutex_t mutex_planificacion;
extern sem_t sem_respuesta_memoria;
extern sem_t sem_cpus_desalojadas;
extern sem_t sem_compactacion_finalizada;

void* servidor_cpu(void* arg);
void* manejar_cpu(void* arg);
t_cpu* asignar_cpu_libre(t_pcb* proceso);
void atender_syscall(t_cpu* cpu, t_pcb* proceso);
void liberar_cpu(t_cpu* cpu);
void* escuchar_kernel_memory(void* arg);
bool es_notificacion(uint32_t opcode);
void  manejar_notificacion(uint32_t opcode, void* payload);
void* servidor_io(void* arg);
void* manejar_io(void* arg);
t_io* buscar_io_libre(char* tipo, t_pcb* proceso);
t_respuesta_memoria consultar_memoria(uint32_t opcode, void* payload, uint32_t size);
void mutex_lock(t_cpu* cpu, t_pcb* proceso, char* nombre);
void mutex_unlock(t_cpu* cpu, t_pcb* proceso, char* nombre);
void intentar_desalojar(t_pcb* proceso);
t_pedido_io* sacar_pedido_io_por_tipo(char* tipo);
void gestionar_pedido_io(char* tipo, t_pcb* proceso, uint32_t opcode, void* payload, uint32_t size, uint32_t direccion_stdin);
void ejecutar_compactacion(t_cpu* cpu_solicitante, t_pcb* proceso, t_crear_segmento segmento);

#endif