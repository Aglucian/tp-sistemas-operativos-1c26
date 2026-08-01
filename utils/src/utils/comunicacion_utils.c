#include "comunicacion_utils.h"

// =============================================================================
//  Envio y recepcion de mensajes con header
// =============================================================================

bool enviar_mensaje(int socket, uint32_t opcode, const void* payload, uint32_t payload_size)
{
    if (payload_size > 0 && payload == NULL) {
        return false;
    }

    t_header header = { .opcode = opcode, .payload_size = payload_size };

    return enviar_todo(socket, &header, sizeof(header)) &&
        (payload_size == 0 || enviar_todo(socket, payload, payload_size));
}

int recibir_mensaje(int socket, uint32_t* opcode, void** payload, uint32_t* payload_size)
{
    t_header header;

    int bytes = recibir_todo(socket, &header, sizeof(t_header));
    if (bytes <= 0) {
        *opcode       = 0;
        *payload      = NULL;
        *payload_size = 0;
        return bytes;
    }

    *opcode       = header.opcode;
    *payload_size = header.payload_size;

    if (header.payload_size > 0) {
        *payload = malloc(header.payload_size);
        bytes = recibir_todo(socket, *payload, header.payload_size);
        if (bytes <= 0) {
            free(*payload);
            *payload      = NULL;
            *payload_size = 0;
        }
    } else {
        *payload = NULL;
    }

    return bytes;
}

// =============================================================================
//  Servidor
// =============================================================================

void lanzar_servidor(char* puerto, char* tipo_conexion, t_log* logger,
                     pthread_t* hilo, manejador_conexion_t manejador)
{
    int socket_servidor = crear_servidor(puerto, logger);

    parametros_servidor* params = malloc(sizeof(parametros_servidor));
    params->socket_servidor = socket_servidor;
    params->tipo_conexion   = tipo_conexion;
    params->logger          = logger;
    params->manejador       = manejador;

    pthread_create(hilo, NULL, (void*) bucle_aceptar_clientes, (void*) params);
    log_info(logger, "Servidor de %s iniciado en puerto %s", tipo_conexion, puerto);
}

void* bucle_aceptar_clientes(void* parametros_void)
{
    parametros_servidor* params = (parametros_servidor*) parametros_void;
    int    socket_servidor = params->socket_servidor;
    char*  tipo_conexion   = params->tipo_conexion;
    t_log* logger          = params->logger;
    manejador_conexion_t manejador = params->manejador;

    free(params);

    while (1) {
        int* socket_cliente = malloc(sizeof(int));
        *socket_cliente = accept(socket_servidor, NULL, NULL);

        log_info(logger, "Nueva conexion de %s aceptada (FD=%d)", tipo_conexion, *socket_cliente);

        if (handshake_servidor(*socket_cliente, logger) != 0) {
            log_error(logger, "Handshake fallido con %s, cerrando conexion", tipo_conexion);
            close(*socket_cliente);
            free(socket_cliente);
            continue;
        }

        pthread_t hilo_cliente;
        pthread_create(&hilo_cliente, NULL, (void*) manejador, (void*) socket_cliente);
        pthread_detach(hilo_cliente);
    }

    return NULL;
}

int handshake_servidor(int socket_cliente, t_log* logger)
{
    uint32_t opcode, tamanio;
    void*    payload;

    if (recibir_mensaje(socket_cliente, &opcode, &payload, &tamanio) <= 0) {
        log_error(logger, "Error recibiendo handshake del cliente");
        return -1;
    }

    // Validar que sea un opcode de handshake conocido (0x0001 a 0x0006)
    if (opcode >= OP_HANDSHAKE_KS && opcode <= OP_HANDSHAKE_SWAP) {
        enviar_mensaje(socket_cliente, OP_ACK, NULL, 0);
        log_info(logger, "Handshake OK (opcode=0x%04X)", opcode);
    } else {
        log_error(logger, "Handshake rechazado: opcode desconocido 0x%04X", opcode);
        enviar_mensaje(socket_cliente, 0xFFFF, NULL, 0);
        free(payload);
        return -1;
    }

    free(payload);
    return 0;
}

// =============================================================================
//  Cliente
// =============================================================================

int buscar_puerto_en_rango(char* ip, char* puerto_desde, char* puerto_hasta, t_log* logger)
{
    int desde = atoi(puerto_desde);
    int hasta = atoi(puerto_hasta);

    for (int puerto = desde; puerto <= hasta; puerto++) {
        char puerto_str[10];
        snprintf(puerto_str, sizeof(puerto_str), "%d", puerto);
        log_info(logger, "Probando conexion en %s:%s ...", ip, puerto_str);

        int socket_fd = crear_conexion(ip, puerto_str, logger);
        if (socket_fd != -1) {
            log_info(logger, "Conexion exitosa en puerto %s", puerto_str);
            return socket_fd;
        }
    }

    log_error(logger, "No se encontro servidor en el rango %s-%s en %s", puerto_desde, puerto_hasta, ip);
    return -1;
}

int handshake_client(int socket, uint32_t opcode_handshake,
                     void* identificacion, uint32_t tamanio_ident, t_log* logger)
{
    if (enviar_mensaje(socket, opcode_handshake, identificacion, tamanio_ident) <= 0) {
        log_error(logger, "Error enviando handshake");
        return -1;
    }

    uint32_t opcode_resp, tamanio_resp;
    void*    payload_resp;

    if (recibir_mensaje(socket, &opcode_resp, &payload_resp, &tamanio_resp) <= 0) {
        log_error(logger, "Error recibiendo respuesta del handshake");
        return -1;
    }

    if (opcode_resp == OP_ACK) {
        log_info(logger, "Handshake OK");
    } else {
        log_error(logger, "Handshake rechazado (respuesta=0x%04X)", opcode_resp);
        free(payload_resp);
        return -1;
    }

    free(payload_resp);
    return 0;
}

// =============================================================================
//  Utilidades
// =============================================================================

void cerrar_conexion(int socket)
{
    close(socket);
}
