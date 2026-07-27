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
    OBTENER_INSTRUCCIONES,
    LEER_MEMORIA,
    ESCRIBIR_MEMORIA,
    GUARDAR_CONTEXTO,
    OBTENER_CONTEXTO,
    //entre kernel memory y kernel scheduler
    OBTENER_ESPACIO_LIBRE,
    CREAR_PROCESO,
    CREAR_SEGMENTO,
    CPU_DESALOJADAS,
    ELIMINAR_SEGMENTO,
    LEER_DATOS,
    ESCRIBIR_DATOS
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