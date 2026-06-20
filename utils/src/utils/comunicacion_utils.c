#include "comunicacion_utils.h"

// =============================================================================
//  Bajo nivel — transferencia completa
// =============================================================================

int enviar_todo(int socket, void* buffer, size_t tamanio)
{
    size_t enviado = 0;
    while (enviado < tamanio) {
        int resultado = send(socket, (char*)buffer + enviado, tamanio - enviado, 0);
        if (resultado <= 0)
            return resultado;
        enviado += resultado;
    }
    return enviado;
}

int recibir_todo(int socket, void* buffer, size_t tamanio)
{
    size_t recibido = 0;
    while (recibido < tamanio) {
        int resultado = recv(socket, (char*)buffer + recibido, tamanio - recibido, MSG_WAITALL);
        if (resultado <= 0)
            return resultado;
        recibido += resultado;
    }
    return recibido;
}

// =============================================================================
//  Envio y recepcion de mensajes con header
// =============================================================================

int enviar_mensaje(int socket, uint32_t opcode, void* payload, uint32_t tamanio_payload)
{
    t_header header = { .opcode = opcode, .tamanio_payload = tamanio_payload };
    uint32_t total = sizeof(t_header) + tamanio_payload;
    void* buffer = malloc(total);

    memcpy(buffer, &header, sizeof(t_header));
    if (tamanio_payload > 0 && payload != NULL) {
        memcpy((char*)buffer + sizeof(t_header), payload, tamanio_payload);
    }

    int resultado = enviar_todo(socket, buffer, total);
    free(buffer);
    return resultado;
}

int recibir_mensaje(int socket, uint32_t* opcode, void** payload, uint32_t* tamanio_payload)
{
    t_header header;

    int bytes = recibir_todo(socket, &header, sizeof(t_header));
    if (bytes <= 0) {
        *opcode          = 0;
        *payload         = NULL;
        *tamanio_payload = 0;
        return bytes;
    }

    *opcode          = header.opcode;
    *tamanio_payload = header.tamanio_payload;

    if (header.tamanio_payload > 0) {
        *payload = malloc(header.tamanio_payload);
        bytes = recibir_todo(socket, *payload, header.tamanio_payload);
        if (bytes <= 0) {
            free(*payload);
            *payload         = NULL;
            *tamanio_payload = 0;
        }
    } else {
        *payload = NULL;
    }

    return bytes;
}

// =============================================================================
//  Servidor
// =============================================================================

int crear_servidor(char* puerto, t_log* logger)
{
    struct addrinfo hints, *servinfo;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_PASSIVE;

    int err = getaddrinfo(NULL, puerto, &hints, &servinfo);
    if (err != 0) {
        log_error(logger, "getaddrinfo fallo: %s", gai_strerror(err));
        abort();
    }

    int socket_servidor = socket(servinfo->ai_family,
                                 servinfo->ai_socktype,
                                 servinfo->ai_protocol);
    if (socket_servidor == -1) {
        log_error(logger, "No se pudo crear el socket del servidor");
        freeaddrinfo(servinfo);
        abort();
    }

    // Permitir reusar el puerto inmediatamente despues de cerrar
    err = setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int));
    if (err == -1) {
        log_error(logger, "Fallo setsockopt");
        freeaddrinfo(servinfo);
        abort();
    }

    err = bind(socket_servidor, servinfo->ai_addr, servinfo->ai_addrlen);
    if (err == -1) {
        log_error(logger, "No se pudo hacer bind en el puerto %s", puerto);
        freeaddrinfo(servinfo);
        abort();
    }

    err = listen(socket_servidor, SOMAXCONN);
    if (err == -1) {
        log_error(logger, "No se pudo hacer listen");
        freeaddrinfo(servinfo);
        abort();
    }

    freeaddrinfo(servinfo);
    log_info(logger, "Servidor listo en puerto %s", puerto);
    return socket_servidor;
}

void iniciar_servidor(char* puerto, char* tipo_conexion, t_log* logger,
                      pthread_t* hilo, manejador_conexion_t manejador)
{
    int socket_servidor = crear_servidor(puerto, logger);

    parametros_servidor* params = malloc(sizeof(parametros_servidor));
    params->socket_servidor = socket_servidor;
    params->tipo_conexion   = tipo_conexion;
    params->logger          = logger;
    params->manejador       = manejador;

    pthread_create(hilo, NULL, (void*) aceptar_clientes, (void*) params);
    log_info(logger, "Servidor de %s iniciado en puerto %s", tipo_conexion, puerto);
}

void* aceptar_clientes(void* parametros_void)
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

        if (estrechar_mano_servidor(*socket_cliente, logger) != 0) {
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

int estrechar_mano_servidor(int socket_cliente, t_log* logger)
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

int crear_conexion(char* ip, char* puerto, t_log* logger)
{
    struct addrinfo hints, *servinfo;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    int err = getaddrinfo(ip, puerto, &hints, &servinfo);
    if (err != 0) {
        log_error(logger, "getaddrinfo fallo: %s", gai_strerror(err));
        return -1;
    }

    int socket_cliente = socket(servinfo->ai_family,
                                servinfo->ai_socktype,
                                servinfo->ai_protocol);
    if (socket_cliente == -1) {
        log_error(logger, "No se pudo crear el socket del cliente");
        freeaddrinfo(servinfo);
        return -1;
    }

    int resultado = connect(socket_cliente, servinfo->ai_addr, servinfo->ai_addrlen);
    freeaddrinfo(servinfo);

    if (resultado == -1) {
        if (errno == ECONNREFUSED) {
            log_warning(logger, "Puerto %s:%s cerrado, no hay servidor escuchando", ip, puerto);
        } else {
            log_warning(logger, "Error conectando a %s:%s — %s", ip, puerto, strerror(errno));
        }
        close(socket_cliente);
        return -1;
    }

    log_info(logger, "Conectado a %s:%s (FD=%d)", ip, puerto, socket_cliente);
    return socket_cliente;
}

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

int estrechar_mano_cliente(int socket, uint32_t opcode_handshake,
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
