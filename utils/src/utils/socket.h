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

typedef struct{
    int socket_servidor;
    char* tipo_conexion;
    t_log* logger;
} parametros_conexion;

typedef struct{
    int* socket_cliente;
    t_log* logger;
} parametros_atender;

int crear_servidor(char*, t_log*);
void* esperar_cliente(void*);
int recibir_operacion(int);
void handshake_server(int, t_log*);
void* atender_cliente(void*);
void iniciar_servidor(char*, char*, t_log*, pthread_t*);

int crear_conexion(char *, char*);
void handshake_cliente(int, t_log*);
void liberar_conexion(int);
int iniciar_conexion(char*, char*, t_log*);

#endif /* SOCKET_H_ */