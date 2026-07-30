#ifndef SOCKET_H_
#define SOCKET_H_

#include<stdlib.h>
#include<stdio.h>
#include<sys/socket.h>
#include<unistd.h>
#include<netdb.h>
#include<commons/log.h>
#include<errno.h> // Necesario para leer el código del error

#include<string.h>
#include<stdint.h>
#include<stdbool.h>
#include<commons/error.h>
#include <pthread.h>

typedef struct {
    uint32_t opcode;
    uint32_t payload_size;
} __attribute__((packed)) t_header;

_Static_assert(sizeof(t_header) == 8,
               "t_header debe ocupar exactamente 8 bytes");

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_compact_required;

_Static_assert(sizeof(t_compact_required) == 12,
               "t_compact_required debe ocupar exactamente 12 bytes");

typedef struct {
    uint32_t pid;
    uint8_t exito;
} __attribute__((packed)) t_dessuspender_resultado;

_Static_assert(sizeof(t_dessuspender_resultado) == 5,
               "t_dessuspender_resultado debe ocupar exactamente 5 bytes");

typedef void (*t_handler)(int cod_op, int socket, t_log* logger);

typedef struct{
    int socket_servidor;
    char* tipo_conexion;
    t_log* logger;
    t_handler handler;
} parametros_conexion;

typedef struct{
    int* socket_cliente;
    t_log* logger;
    t_handler handler;
} parametros_atender;

// codigos de operación
typedef enum {
    //entre kernel memory y cpu
    OPCODE_HANDSHAKE_CPU_KM = 0x0002,
    OPCODE_ACK = 0x00FF,
    OPCODE_FETCH_INSTRUCTION = 0x0301,
    OPCODE_INSTRUCTION_RSP = 0x0302,
    OPCODE_GET_CONTEXT = 0x0303,
    OPCODE_CONTEXT_RSP = 0x0304,
    OPCODE_SAVE_CONTEXT = 0x0305,
    //entre kernel memory y kernel scheduler
    OPCODE_CREATE_PROCESS = 0x0101,
    OPCODE_CREATE_SEGMENT = 0x0102,
    OPCODE_COMPACT_REQUIRED = 0x010B,
    OPCODE_DELETE_SEGMENT = 0x0103,
    OPCODE_SUSPEND_PROCESS = 0x0104,
    OPCODE_UNSUSPEND_PROCESS = 0x0105,
    OPCODE_UNSUSPEND_RESULT = 0x0106,
    OPCODE_FINISH_PROCESS = 0x0107,
    OPCODE_READ_MEMORY = 0x0108,
    OPCODE_READ_MEMORY_RSP = 0x0109,
    OPCODE_WRITE_MEMORY = 0x010A,
    OPCODE_COMPACT_ACK = 0x010C,
    OPCODE_COMPACT_FINISHED = 0x010D,
    OPCODE_MEMORY_CORRUPTED = 0x010E,
    OPCODE_NEW_MS_AVAILABLE = 0x010F,
    // entre kernel memory y memory stick
    OPCODE_KM_MS_READ = 0x0501,
    OPCODE_KM_MS_READ_RSP = 0x0502,
    OPCODE_KM_MS_WRITE = 0x0503,
    // entre kernel memory y cpu
    OPCODE_MS_WRITE = 0x0403,
    OPCODE_MS_READ_RSP = 0x0402,
    OPCODE_MS_READ = 0x0401,

} op_code;

int crear_servidor(char*, t_log*);
void* esperar_cliente(void*);
int recibir_operacion(int);
void handshake_server(int, t_log*);
void* atender_cliente(void*);
void iniciar_servidor(char*, char*, t_log*, pthread_t*, t_handler handler);
int recibir_operacion(int);

int crear_conexion(char *, char*, t_log*);
void handshake_cliente(int, t_log*);
void liberar_conexion(int);
int iniciar_conexion(char*, char*, t_log*);
bool enviar_todo(int socket, const void* datos, size_t tamanio);
bool recibir_todo(int socket, void* destino, size_t tamanio);

#endif /* SOCKET_H_ */
