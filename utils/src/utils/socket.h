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
#include<commons/error.h>
#include <pthread.h>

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
    OBTENER_ESPACIO_LIBRE,
    OPCODE_CREATE_PROCESS,
    OPCODE_CREATE_SEGMENT,
    OPCODE_COMPACT_REQUIRED,
    OPCODE_DELETE_SEGMENT,
    OPCODE_SUSPEND_PROCESS,
    OPCODE_UNSUSPEND_PROCESS,
    OPCODE_FINISH_PROCESS,
    OPCODE_READ_MEMORY,
    OPCODE_WRITE_MEMORY,
    OPCODE_COMPACT_ACK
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

#endif /* SOCKET_H_ */
