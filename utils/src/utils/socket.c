#include "socket.h"

// =============================================================================
//  Wrappers que redirigen a comunicacion_utils
// =============================================================================

int crear_servidor(char* puerto, t_log* logger) {
    return crear_servidor(puerto, logger);
}

int crear_conexion(char* ip, char* puerto, t_log* logger) {
    return crear_conexion(ip, puerto, logger);
}

void liberar_conexion(int socket_cliente) {
    cerrar_conexion(socket_cliente);
}

// =============================================================================
//  Protocolo viejo — mantenido por retrocompatibilidad
//  Estos modulos todavia usan handshake con numero magico 99 y reciben
//  opcodes como int32_t suelto (sin header de 8 bytes).
//  Se espera que migren gradualmente al nuevo protocolo de comunicacion_utils.
// =============================================================================

void handshake_server(int socket_cliente, t_log* logger)
{
    size_t bytes;

    int32_t handshake;
    int32_t resultOk    =  0;
    int32_t resultError = -1;

    bytes = recv(socket_cliente, &handshake, sizeof(int32_t), MSG_WAITALL);
    (void)bytes;

    if (handshake == 99) {
        bytes = send(socket_cliente, &resultOk, sizeof(int32_t), 0);
        log_info(logger, "Handshake OK (protocolo viejo)");
    } else {
        bytes = send(socket_cliente, &resultError, sizeof(int32_t), 0);
        log_info(logger, "Handshake ERROR (protocolo viejo)");
    }
    (void)bytes;
}

void handshake_cliente(int socket_cliente, t_log* logger)
{
    size_t bytes;

    int32_t handshake = 99;
    int32_t result;

    bytes = send(socket_cliente, &handshake, sizeof(int32_t), 0);
    bytes = recv(socket_cliente, &result, sizeof(int32_t), MSG_WAITALL);

    if (result == 0) {
        log_info(logger, "Handshake OK (protocolo viejo)");
    } else {
        log_info(logger, "Handshake ERROR (protocolo viejo)");
    }
    (void)bytes;
}

int recibir_operacion(int socket_cliente)
{
    int cod_op;
    int bytes = recv(socket_cliente, &cod_op, sizeof(int32_t), MSG_WAITALL);
    if (bytes > 0) {
        return cod_op;
    } else {
        return -1;
    }
}

void* atender_cliente(void* parametros)
{
    parametros_atender* args  = (parametros_atender*) parametros;
    int*  cliente  = args->socket_cliente;
    t_log* logger  = args->logger;
    t_handler handler = args->handler;

    int socket_actual = *cliente;
    free(parametros);

    while (1) {
        int cod_op = recibir_operacion(socket_actual);

        if (cod_op == -1) {
            log_error(logger, "Cliente desconectado (FD=%d)", socket_actual);
            close(socket_actual);
            free(cliente);
            return NULL;
        }

        handler(cod_op, socket_actual, logger);
    }

    return NULL;
}

void* esperar_cliente(void* parametros)
{
    parametros_conexion* args = (parametros_conexion*) parametros;
    int    socket_servidor = args->socket_servidor;
    char*  tipo_conexion   = args->tipo_conexion;
    t_log* logger          = args->logger;
    t_handler handler      = args->handler;

    free(parametros);

    while (1) {
        pthread_t hilo;
        int* socket_cliente = malloc(sizeof(int));
        *socket_cliente = accept(socket_servidor, NULL, NULL);

        log_info(logger, "Se recibio conexion de %s (FD=%d)", tipo_conexion, *socket_cliente);
        handshake_server(*socket_cliente, logger);

        parametros_atender* params_atender = malloc(sizeof(parametros_atender));
        params_atender->socket_cliente = socket_cliente;
        params_atender->logger         = logger;
        params_atender->handler        = handler;

        pthread_create(&hilo, NULL, (void*) atender_cliente, (void*) params_atender);
        pthread_detach(hilo);
    }

    return NULL;
}

void iniciar_servidor(char* puerto, char* tipo_conexion, t_log* logger, pthread_t* thread, t_handler handler)
{
    int socket_servidor = crear_servidor(puerto, logger);
    log_info(logger, "Servidor %s listo para recibir conexiones (protocolo viejo)", tipo_conexion);

    parametros_conexion* params = malloc(sizeof(parametros_conexion));
    params->socket_servidor = socket_servidor;
    params->tipo_conexion   = tipo_conexion;
    params->logger          = logger;
    params->handler         = handler;

    pthread_create(thread, NULL, (void*) esperar_cliente, (void*) params);
}

int iniciar_conexion(char* ip, char* puerto, t_log* logger)
{
    int socket_fd = crear_conexion(ip, puerto, logger);
    if (socket_fd == -1) {
        log_warning(logger, "No se pudo establecer la conexion. Abortando handshake.");
        return -1;
    }

    log_info(logger, "Conexion creada puerto:%s, ip:%s", puerto, ip);
    handshake_cliente(socket_fd, logger);

    // CORREGIDO: antes se llamaba a liberar_conexion aca, lo que rompia
    // cualquier uso posterior del socket. Ahora se devuelve abierto.
    return socket_fd;
}
