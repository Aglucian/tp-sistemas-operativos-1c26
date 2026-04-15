#include"socket.h"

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
	log_trace(logger, "Listo para escuchar a mi cliente ;) ");

	return socket_servidor;
}

void* esperar_cliente(void* parametros)
{
	parametros_conexion* argumentos = (parametros_conexion*) parametros;
	int socket_servidor = argumentos->socket_servidor;
	char* tipo_conexion = argumentos->tipo_conexion; 
	t_log* logger = argumentos->logger;
	free(parametros);

	log_info(logger, "esperar_cliente");
	
	// Creamos un hilo para atender cada conexion entrante
	while (1) {
        pthread_t thread;
        int *socket_cliente = malloc(sizeof(int));
        *socket_cliente = accept(socket_servidor, NULL, NULL);
		log_info(logger, "Se recibio conexion de %s", tipo_conexion);
		handshake_server(*socket_cliente, logger);

        parametros_atender* parametros = malloc(sizeof(parametros_atender));
        parametros->socket_cliente = socket_cliente;
        parametros->logger = logger;

		pthread_create(&thread, NULL, (void*) atender_cliente, (void*)parametros);
		pthread_detach(thread);
    }
	pthread_exit (NULL);
	return NULL;
}

void handshake_server(int socket_cliente, t_log* logger){
	
	// Variable para llevar conteo de bytes enviados/recibidos
	size_t bytes;
	
	int32_t handshake;
	int32_t resultOk = 0;
	int32_t resultError = -1;

	bytes = recv(socket_cliente, &handshake, sizeof(int32_t), MSG_WAITALL);
	log_info(logger, "bytes recibidos %lu", bytes);
	
	if (handshake == 99) {
    	bytes = send(socket_cliente, &resultOk, sizeof(int32_t), 0);
		log_info(logger, "Handshake OK");
	} else {
    	bytes = send(socket_cliente, &resultError, sizeof(int32_t), 0);
		log_info(logger, "Handshake ERROR");
	}
}

void iniciar_servidor(char* puerto, char* tipo_conexion, t_log* logger, pthread_t* thread) {
    
    int socket = crear_servidor(puerto, logger);
    log_info(logger, "Servidor %s listo para recibir conexiones", tipo_conexion);
    
    parametros_conexion* parametros = malloc(sizeof(parametros_conexion));
    parametros->socket_servidor = socket;
    parametros->tipo_conexion = tipo_conexion;
    parametros->logger = logger;

    pthread_create(thread, NULL, (void*) esperar_cliente, (void*) parametros);
}


//--------------------CLIENTE-----------------------

int crear_conexion(char *ip, char* puerto)
{
	int err;
	
	struct addrinfo hints;
	struct addrinfo *server_info;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_flags = AI_PASSIVE;

	getaddrinfo(ip, puerto, &hints, &server_info);

	// Socket cliente.
	int socket_cliente = 0;

	socket_cliente = socket(server_info->ai_family,
                            server_info->ai_socktype,
                            server_info->ai_protocol);

	if(socket_cliente == -1){
		 error_show("No se pudo crear socket del cliente");
		 abort();
	}						

	// Ahora que tenemos el socket, vamos a conectarlo
    err = connect(socket_cliente, server_info->ai_addr, server_info->ai_addrlen);

	if (err == -1) {
    	error_show("No se pudo hacer connect");
    	abort();
	}

	freeaddrinfo(server_info);

	return socket_cliente;
}

void handshake_cliente(int socket_cliente, t_log* logger){

    size_t bytes;
	int32_t handshake = 99;
	int32_t result;

	bytes = send(socket_cliente, &handshake, sizeof(int32_t), 0);
	log_info(logger, "bytes enviados %lu", bytes);
	bytes = recv(socket_cliente, &result, sizeof(int32_t), MSG_WAITALL);

	if (result == 0) {
    	// Handshake OK
		log_info(logger, "Handshake OK");
	} else {
    	// Handshake ERROR
		log_info(logger, "Handshake ERROR");
	}
}

void liberar_conexion(int socket_cliente)
{
	close(socket_cliente);
}

int iniciar_conexion(char* ip, char* puerto, t_log* logger) {
    
    int socket = crear_conexion(ip, puerto);
    handshake_cliente(socket, logger);
	liberar_conexion(socket);

	return socket;
}