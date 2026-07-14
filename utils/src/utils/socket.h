#ifndef SOCKET_H_
#define SOCKET_H_

// =============================================================================
//  Wrapper de retrocompatibilidad — incluye la biblioteca unificada nueva
// =============================================================================
#include <utils/comunicacion_utils.h>

// =============================================================================
//  Tipos legacy (mantenidos para no romper modulos viejos)
// =============================================================================

typedef struct {
    int     socket_servidor;
    char*   tipo_conexion;
    t_log*  logger;
    void    (*handler)(int cod_op, int socket, t_log* logger);  // deprecado
} parametros_conexion;

typedef struct {
    int*    socket_cliente;
    t_log*  logger;
    void    (*handler)(int cod_op, int socket, t_log* logger);  // deprecado
} parametros_atender;

// Deprecado — los modulos deben migrar a usar los opcodes del protocolo nuevo
typedef enum {
    OBTENER_INSTRUCCIONES,
    OBTENER_ESPACIO_LIBRE,
    LEER_MEMORIA,
    ESCRIBIR_MEMORIA,
    GUARDAR_CONTEXTO,
    OBTENER_CONTEXTO,
    CREAR_PROCESO
} op_code;

typedef void (*t_handler)(int cod_op, int socket, t_log* logger);  // deprecado

// =============================================================================
//  Funciones legacy (wrappers que delegan a comunicacion_utils o mantienen
//  el protocolo viejo por retrocompatibilidad)
// =============================================================================

// --- Redirigen a comunicacion_utils ---
int  crear_servidor(char* puerto, t_log* logger);
int  crear_conexion(char* ip, char* puerto, t_log* logger);
void liberar_conexion(int socket_cliente);

// --- Mantienen protocolo viejo (handshake con numero magico 99) ---
void handshake_server(int socket_cliente, t_log* logger);
void handshake_cliente(int socket_cliente, t_log* logger);
int  recibir_operacion(int socket_cliente);
void* atender_cliente(void* parametros);
void* esperar_cliente(void* parametros);
void iniciar_servidor(char* puerto, char* tipo_conexion, t_log* logger, pthread_t* thread, t_handler handler);
int  iniciar_conexion(char* ip, char* puerto, t_log* logger);

#endif /* SOCKET_H_ */
