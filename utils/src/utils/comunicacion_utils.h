#ifndef COMUNICACION_UTILS_H_
#define COMUNICACION_UTILS_H_

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netdb.h>
#include <commons/log.h>
#include <pthread.h>
#include <utils/socket.h>

// =============================================================================
//  Opcodes de handshake (compartidos entre todos los modulos)
// =============================================================================

#define OP_HANDSHAKE_KS          0x0001   // Kernel Scheduler  → Kernel Memory
#define OP_HANDSHAKE_CPU_KM      0x0002   // CPU               → Kernel Memory / Memory Stick
#define OP_HANDSHAKE_CPU_KS      0x0003   // CPU               → Kernel Scheduler
#define OP_HANDSHAKE_IO          0x0004   // IO                → Kernel Scheduler
#define OP_HANDSHAKE_MS          0x0005   // Memory Stick      → Kernel Memory
#define OP_HANDSHAKE_SWAP        0x0006   // SWAP              → Kernel Memory
#define OP_ACK                   0x00FF   // Confirmacion generica

// =============================================================================
//  Tipos para el servidor
// =============================================================================

typedef void (*manejador_conexion_t)(int socket_cliente, t_log* logger);

typedef struct {
    int                   socket_servidor;
    char*                 tipo_conexion;
    t_log*                logger;
    manejador_conexion_t  manejador;
} parametros_servidor;

// =============================================================================
//  Envio y recepcion de mensajes con header
// =============================================================================

bool enviar_mensaje(int socket, uint32_t opcode, const void* payload, uint32_t tamanio_payload);
int recibir_mensaje(int socket, uint32_t* opcode, void** payload, uint32_t* tamanio_payload);

// =============================================================================
//  Servidor
// =============================================================================

void lanzar_servidor(char* puerto, char* tipo_conexion, t_log* logger,
                     pthread_t* hilo, manejador_conexion_t manejador);
void* bucle_aceptar_clientes(void* parametros_void);
int  handshake_servidor(int socket_cliente, t_log* logger);

// =============================================================================
//  Cliente
// =============================================================================

int buscar_puerto_en_rango(char* ip, char* puerto_desde, char* puerto_hasta, t_log* logger);
int handshake_client(int socket, uint32_t opcode_handshake,
                     void* identificacion, uint32_t tamanio_ident, t_log* logger);

// =============================================================================
//  Utilidades
// =============================================================================

void cerrar_conexion(int socket);

#endif /* COMUNICACION_UTILS_H_ */
