#ifndef CPU_COMUNICACION_H_
#define CPU_COMUNICACION_H_

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include <utils/comunicacion_utils.h>

extern t_log* logger;

// ============================================================================
// Protocolo de comunicación — CPU (cliente)
// ============================================================================

// t_header viene de <utils/comunicacion_utils.h>

// ----- Opcodes: Handshake (0x0001 – 0x00FF) -----

#define OPCODE_HANDSHAKE_CPU_KM    0x0002
#define OPCODE_HANDSHAKE_CPU_KS    0x0003
#define OPCODE_ACK                 0x00FF

#define MAX_CPU_ID_LEN             32

typedef struct {
    char cpu_id[MAX_CPU_ID_LEN];
} __attribute__((packed)) t_cpu_identificacion;

// ----- Opcodes: KS ↔ CPU (0x0201 – 0x02FF) -----

#define OPCODE_EXECUTE_PROCESS     0x0201
#define OPCODE_INTERRUPT           0x0202
#define OPCODE_PROCESS_RETURNED    0x0203
#define OPCODE_WAIT_PROCESS        0x0204

#define MAX_MOTIVO_LEN             32

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_ejecutar_proceso;

typedef enum {
    INTERRUPT_QUANTUM      = 0,
    INTERRUPT_PREEMPTION   = 1,
    INTERRUPT_COMPACTATION = 2
} t_tipo_interrupcion;

typedef struct {
    uint32_t tipo;
} __attribute__((packed)) t_interrupcion;

typedef struct {
    uint32_t pid;
    char     motivo[MAX_MOTIVO_LEN];
} __attribute__((packed)) t_proceso_devuelto;

// ----- Opcodes: CPU ↔ KM (0x0301 – 0x03FF) -----

#define OPCODE_FETCH_INSTRUCTION   0x0301
#define OPCODE_INSTRUCTION_RSP     0x0302
#define OPCODE_GET_CONTEXT         0x0303
#define OPCODE_CONTEXT_RSP         0x0304
#define OPCODE_SAVE_CONTEXT        0x0305

#define OPCODE_SEGMENT_TABLE      0x0306

typedef struct {
    uint32_t segment_id;
    uint32_t base;
    uint32_t tamanio;
} __attribute__((packed)) t_segmento;

typedef struct {
    uint32_t pid;
    uint32_t cantidad;
    t_segmento segmentos[];  // cantidad entradas
} __attribute__((packed)) t_segment_table;

typedef struct {
    uint32_t pid;
    uint32_t program_counter;
} __attribute__((packed)) t_fetch_instruccion;

typedef struct {
    uint32_t pc;
    uint8_t  ax;
    uint8_t  bx;
    uint8_t  cx;
    uint8_t  dx;
    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
    uint32_t si;
    uint32_t di;
} __attribute__((packed)) t_contexto_cpu;

// ----- Opcodes: CPU ↔ MS (0x0401 – 0x04FF) -----

#define OPCODE_MS_READ             0x0401
#define OPCODE_MS_READ_RSP         0x0402
#define OPCODE_MS_WRITE            0x0403

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
} __attribute__((packed)) t_ms_leer;

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
    uint8_t  datos[];
} __attribute__((packed)) t_ms_escribir;

// ----- Opcodes: Syscalls (0x0801 – 0x08FF) -----

#define OPCODE_SYSCALL_MUTEX_CREATE   0x0801
#define OPCODE_SYSCALL_MUTEX_LOCK     0x0802
#define OPCODE_SYSCALL_MUTEX_UNLOCK   0x0803
#define OPCODE_SYSCALL_MEM_ALLOC      0x0804
#define OPCODE_SYSCALL_MEM_FREE       0x0805
#define OPCODE_SYSCALL_SLEEP          0x0806
#define OPCODE_SYSCALL_STDOUT         0x0807
#define OPCODE_SYSCALL_STDIN          0x0808
#define OPCODE_SYSCALL_INIT_PROC      0x0809
#define OPCODE_SYSCALL_EXIT           0x080A

// ----- Opcodes: Notificaciones KM → CPU (0x0901 – 0x09FF) -----

#define OPCODE_NEW_MS_INFO         0x0901

// ============================================================================
// Estructuras auxiliares
// ============================================================================

typedef struct {
    int       socket;
    uint32_t  base;
    uint32_t  tamanio;
} t_ms_conexion;

typedef struct {
    uint32_t ip_len;
    uint32_t puerto;
    uint32_t base;
    uint32_t tamanio;
    char     ip[];
} __attribute__((packed)) t_new_ms_info;

// ============================================================================
// Bajo nivel — envío / recepción (vienen de <utils/comunicacion_utils.h>)
//   enviar_mensaje, recibir_mensaje, enviar_todo, recibir_todo
// ============================================================================

// ============================================================================
// Conexión
// ============================================================================

int cpu_handshake_km(int socket, char* cpu_id);
int cpu_handshake_ks(int socket, char* cpu_id);
int cpu_conectar_km(char* ip, char* puerto, char* cpu_id, t_log* logger);
int cpu_conectar_ks(char* ip, char* puerto, char* cpu_id, t_log* logger);
int cpu_conectar_ms(char* ip, char* puerto, char* cpu_id, t_log* logger);

int esperar_conexion_rango(char* ip, char* puerto_base, char* puerto_fin, t_log* logger);

// ============================================================================
// Kernel Scheduler
// ============================================================================

int cpu_recibir_proceso(int socket_ks);
int cpu_devolver_proceso(int socket_ks, uint32_t pid, const char* motivo);
int cpu_check_interrupt(int socket_ks, t_tipo_interrupcion* tipo);

int cpu_syscall_mutex_create(int socket_ks, uint32_t pid, const char* nombre);
int cpu_syscall_mutex_lock(int socket_ks, uint32_t pid, const char* nombre);
int cpu_syscall_mutex_unlock(int socket_ks, uint32_t pid, const char* nombre);
int cpu_syscall_mem_alloc(int socket_ks, uint32_t pid, uint32_t segment_id, uint32_t tamanio);
int cpu_syscall_mem_free(int socket_ks, uint32_t pid, uint32_t segment_id);
int cpu_syscall_sleep(int socket_ks, uint32_t pid, uint32_t tiempo_ms);
int cpu_syscall_stdout(int socket_ks, uint32_t pid, uint32_t dir_logica, uint32_t tamanio);
int cpu_syscall_stdin(int socket_ks, uint32_t pid, uint32_t dir_logica, uint32_t tamanio);
int cpu_syscall_init_proc(int socket_ks, uint32_t pid_caller, uint32_t pid_hijo, uint32_t prioridad, const char* path);
int cpu_syscall_exit(int socket_ks, uint32_t pid);

// ============================================================================
// Kernel Memory
// ============================================================================

int cpu_fetch_instruccion(int socket_km, uint32_t pid, uint32_t pc, char** instruccion);
int cpu_obtener_contexto(int socket_km, uint32_t pid, t_contexto_cpu* contexto);
int cpu_obtener_tabla_segmentos(int socket_km, uint32_t pid, t_segmento** tabla, uint32_t* cantidad);
int cpu_guardar_contexto(int socket_km, uint32_t pid, t_contexto_cpu* contexto);

// ============================================================================
// Memory Stick
// ============================================================================

int cpu_ms_leer(int socket_ms, uint32_t dir_fisica, uint32_t tamanio, void** datos, uint32_t* tamanio_leido);
int cpu_ms_escribir(int socket_ms, uint32_t dir_fisica, uint32_t tamanio, void* datos);

// ============================================================================
// Gestión dinámica de Memory Sticks
// ============================================================================

int cpu_procesar_nuevo_ms(int socket_km, t_list** lista_ms, char* cpu_id, t_log* logger);
void ms_destruir_lista(t_list* lista_ms);

#endif /* CPU_COMUNICACION_H_ */
