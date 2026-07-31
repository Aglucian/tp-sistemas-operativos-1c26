#include"socket.h"

bool enviar_todo(int socket, const void* datos, size_t tamanio) {
    size_t bytes_enviados = 0;

    while (bytes_enviados < tamanio) {
        ssize_t resultado = send(
            socket,
            (const char*) datos + bytes_enviados,
            tamanio - bytes_enviados,
            0);

        if (resultado < 0 && errno == EINTR) {
            continue;
        }

        if (resultado <= 0) {
            return false;
        }

        bytes_enviados += (size_t) resultado;
    }

    return true;
}

bool recibir_todo(int socket, void* destino, size_t tamanio) {
    size_t bytes_recibidos = 0;

    while (bytes_recibidos < tamanio) {
        ssize_t resultado = recv(
            socket,
            (char*) destino + bytes_recibidos,
            tamanio - bytes_recibidos,
            0);

        if (resultado < 0 && errno == EINTR) {
            continue;
        }

        if (resultado <= 0) {
            return false;
        }

        bytes_recibidos += (size_t) resultado;
    }

    return true;
}

//------------------SERVIDOR----------------------

int crear_servidor(char* puerto, t_log* logger)
{
    int err;
    
	int socket_servidor;

	struct addrinfo hints, *servinfo;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_flags = AI_PASSIVE;

	err = getaddrinfo(NULL, puerto, &hints, &servinfo);

	// Levantar socket de escucha del Server
	socket_servidor = socket(servinfo->ai_family,
                        		 servinfo->ai_socktype,
                        		 servinfo->ai_protocol);

	if(socket_servidor == -1){
		 error_show("No se pudo crear socket del servidor :( ");
		 abort();
	}

	// Configuracion para varios sockets al mismo tiempo
	err = setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEPORT, &(int){1}, sizeof(int));
	
	// Asociar socket al puerto 
	err = bind(socket_servidor, servinfo->ai_addr, servinfo->ai_addrlen);

	if (err == -1) {
    	error_show("No se pudo hacer bind :( ");
    	abort();
	}

	// Recibir conexiones entrantes
    err = listen(socket_servidor, SOMAXCONN);

	if (err == -1) {
    	error_show("No se pudo hacer listen :( ");
    	abort();
	}

	freeaddrinfo(servinfo);
	if (logger != NULL) log_trace(logger, "Listo para escuchar a mi cliente ;) ");

	return socket_servidor;
}

void* esperar_cliente(void* parametros)
{
	parametros_conexion* argumentos = (parametros_conexion*) parametros;
	int socket_servidor = argumentos->socket_servidor;
	char* tipo_conexion = argumentos->tipo_conexion;
	t_handler handler = argumentos->handler;
	 
	t_log* logger = argumentos->logger;
	free(argumentos);

	if (logger != NULL) log_info(logger, "esperar_cliente");
	
	// Creamos un hilo para atender cada conexion entrante
	while (1) {
        pthread_t thread;
        int *socket_cliente = malloc(sizeof(int));

        if (socket_cliente == NULL) {
            if (logger != NULL) log_error(logger, "No se pudo reservar memoria para el socket cliente");
            continue;
        }

        *socket_cliente = accept(socket_servidor, NULL, NULL);
		if (logger != NULL) log_info(logger, "Se recibio conexion de %s", tipo_conexion);
		handshake_server(*socket_cliente, logger);

        parametros_atender* parametros_cliente = malloc(sizeof(parametros_atender));

        if (parametros_cliente == NULL) {
            if (logger != NULL) log_error(logger, "No se pudo reservar memoria para atender al cliente");
            close(*socket_cliente);
            free(socket_cliente);
            continue;
        }

        parametros_cliente->socket_cliente = socket_cliente;
        parametros_cliente->logger = logger;
        parametros_cliente->handler = handler;

		pthread_create(&thread, NULL, (void*) atender_cliente, (void*)parametros_cliente);
		pthread_detach(thread);
    }
	pthread_exit (NULL);
	return NULL;
}

void handshake_server(int socket_cliente, t_log* logger){
	int32_t handshake;
	int32_t resultOk = 0;
	int32_t resultError = -1;

	if (!recibir_todo(socket_cliente, &handshake, sizeof(handshake))) {
		if (logger != NULL) log_error(logger, "No se pudo recibir el handshake");
		return;
	}

	if (logger != NULL) log_info(logger, "bytes recibidos %lu", sizeof(handshake));
	
	if (handshake == 99) {
		enviar_todo(socket_cliente, &resultOk, sizeof(resultOk));
		if (logger != NULL) log_info(logger, "Handshake OK");
	} else {
		enviar_todo(socket_cliente, &resultError, sizeof(resultError));
		if (logger != NULL) log_info(logger, "Handshake ERROR");
	}
}
int recibir_operacion(int socket_cliente){
	int cod_op;

    if (recibir_todo(socket_cliente, &cod_op, sizeof(cod_op))) {
        return cod_op;
    } else {
        return -1; 
    }
}
void* atender_cliente(void* parametros){

	parametros_atender* argumentos = (parametros_atender*) parametros;
	int* cliente = argumentos->socket_cliente;
	t_log* logger = argumentos->logger;
	t_handler handler = argumentos->handler;
	
	int socket_actual = *cliente;
	free(parametros);
	
	if (logger != NULL) log_info(logger, "atender_cliente");
    
    while (1) {
		int cod_op = recibir_operacion(socket_actual);
		
		if (cod_op == -1) {
			if (logger != NULL) log_error(logger, "Cliente desconectado");
            close(socket_actual);
            free(cliente);
            return NULL;
        }

		handler(cod_op, socket_actual,logger); //se atiende en cada modulo
	}

	return NULL;
}

void iniciar_servidor(char* puerto, char* tipo_conexion, t_log* logger, pthread_t* thread, t_handler handler) {
    
    int socket = crear_servidor(puerto, logger);
    if (logger != NULL) log_info(logger, "Servidor %s listo para recibir conexiones", tipo_conexion);
    
    parametros_conexion* parametros = malloc(sizeof(parametros_conexion));
    parametros->socket_servidor = socket;
    parametros->tipo_conexion = tipo_conexion;
    parametros->logger = logger;
	parametros->handler = handler;

    pthread_create(thread, NULL, (void*) esperar_cliente, (void*) parametros);
}


//--------------------CLIENTE-----------------------

// Retorna el socket conectado, o -1 si hubo un error (ej: puerto sin escuchar)
int crear_conexion(char* ip, char* puerto, t_log* logger) {
    struct addrinfo hints;
    struct addrinfo *server_info;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    getaddrinfo(ip, puerto, &hints, &server_info);

    int socket_cliente = socket(server_info->ai_family,
                                server_info->ai_socktype,
                                server_info->ai_protocol);

    // Intentamos conectar
    int result = connect(socket_cliente, server_info->ai_addr, server_info->ai_addrlen);
    
    freeaddrinfo(server_info); // Ya no lo necesitamos

    if (result == -1) {
        // Falló la conexión. Verificamos si fue porque el puerto estaba "cerrado"
        if (errno == ECONNREFUSED) {
            if (logger != NULL) log_error(logger, "El puerto %s está cerrado. No hay servidor escuchando.", puerto);
        } else {
            if (logger != NULL) log_error(logger, "Error de conexión genérico: %s", strerror(errno));
        }
        
        close(socket_cliente);
        return -1; // Retornamos -1 para avisarle a la otra función que falló
    }

    return socket_cliente; // Éxito: retornamos el File Descriptor del socket
}

void handshake_cliente(int socket_cliente, t_log* logger){

	int32_t handshake = 99;
	int32_t result;

	if (!enviar_todo(socket_cliente, &handshake, sizeof(handshake))) {
		if (logger != NULL) log_error(logger, "No se pudo enviar el handshake");
		return;
	}

	if (logger != NULL) log_info(logger, "bytes enviados %lu", sizeof(handshake));

	if (!recibir_todo(socket_cliente, &result, sizeof(result))) {
		if (logger != NULL) log_error(logger, "No se pudo recibir la respuesta del handshake");
		return;
	}

	if (result == 0) {
    	// Handshake OK
		if (logger != NULL) log_info(logger, "Handshake OK");
	} else {
    	// Handshake ERROR
		if (logger != NULL) log_info(logger, "Handshake ERROR");
	}
}

void liberar_conexion(int socket_cliente)
{
	close(socket_cliente);
}

int iniciar_conexion(char* ip, char* puerto, t_log* logger) {
    
    int socket = crear_conexion(ip, puerto,logger);
	if(socket == -1){
		if (logger != NULL) log_warning(logger,"No se pudo establecer la conexión. Abortando handshake.");
	}
	if (logger != NULL) log_info(logger,"Conexion creada puerto:%s, ip:%s",puerto,ip);
    handshake_cliente(socket, logger);
	liberar_conexion(socket);

	return socket;
}
