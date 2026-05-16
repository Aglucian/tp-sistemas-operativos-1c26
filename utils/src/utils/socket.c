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
int recibir_operacion(int socket_cliente){
	int cod_op;

    int bytes = recv(socket_cliente, &cod_op, sizeof(int32_t), MSG_WAITALL);
    if (bytes > 0) {
        return cod_op;
    } else {
        return -1; 
    }
}
void* atender_cliente(void* parametros){

	parametros_atender* argumentos = (parametros_atender*) parametros;
	int* cliente = argumentos->socket_cliente;
	t_log* logger = argumentos->logger;
	int socket_actual = *cliente;
	free(parametros);
	log_info(logger, "atender_cliente");
    
    while (1) {
		int cod_op = recibir_operacion(socket_actual);
		log_info(logger, "cod_op: %d", cod_op);
		
		switch (cod_op) {
		case OBTENER_INSTRUCCIONES: {
            log_info(logger, "Petición: Obtener lista de instrucciones.");
            
            // recibir PID y PC de la CPU 
            int32_t pid, pc;
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &pc, sizeof(int32_t), MSG_WAITALL);
            
            log_info(logger, "## PID: %d - Obtener instrucción - PC: %d", pid, pc);
            
            // buscar instrucción dummy según el Program Counter
            char instruccion[64];
            if (pc == 0) {
                strcpy(instruccion, "SET AX 10");
            } else if (pc == 1) {
                strcpy(instruccion, "SUM AX BX");
            } else {
                strcpy(instruccion, "EXIT");
            }
            
			log_info(logger, "## PID: %d - Obtener instrucción: %d - Instrucción: %s", pid, pc, instruccion);

            // enviar respuesta serializada de tamaño fijo
            send(socket_actual, instruccion, sizeof(instruccion), 0);
            break;
        }

        case OBTENER_ESPACIO_LIBRE: {
            log_info(logger, "Petición: Obtener espacio libre.");
            int32_t espacio_mock = 4096;

            send(socket_actual, &espacio_mock, sizeof(int32_t), 0);
            break;
        }

        case LEER_MEMORIA: {
            log_info(logger, "Petición: Leer memoria.");
            int32_t pid, direccion_logica, tamanio;
            
            // deserializamos los datos que envía la CPU
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &direccion_logica, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &tamanio, sizeof(int32_t), MSG_WAITALL);
            
            log_info(logger, "## PID: %d - LEER - Dir. Física: %d - Tamaño: %d", pid, dir_fisica_mock, tamanio);
            
            // enviamos el código OK (0) 
            send(socket_actual, &r_ok, sizeof(int32_t), 0);
            
            char* datos_mock = malloc(tamanio);
            memset(datos_mock, 'A', tamanio);
            send(socket_actual, datos_mock, tamanio, 0);
            free(datos_mock);
            break;
        }

        case ESCRIBIR_MEMORIA: {
            log_info(logger, "Petición: Escribir memoria.");
            int32_t pid, direccion_logica, tamanio;
            
            // Deserializamos los metadatos
            recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &direccion_logica, sizeof(int32_t), MSG_WAITALL);
            recv(socket_actual, &tamanio, sizeof(int32_t), MSG_WAITALL);
            
            // Recibimos los bytes que la CPU quería escribir para limpiar el socket, y los descartamos
            char* buffer_descarte = malloc(tamanio);
            recv(socket_actual, buffer_descarte, tamanio, MSG_WAITALL);
            free(buffer_descarte);
            
            
			log_info(logger, "## PID: %d - ESCRIBIR - Dir. Física: %d - Tamaño: %d", pid, dir_fisica_mock, tamanio);

            int32_t w_ok = 0; 
            send(socket_actual, &w_ok, sizeof(int32_t), 0);
            break;
        }

		case GUARDAR_CONTEXTO: {
			int32_t pid;
			recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
			
			// Simulamos recibir los registros de la CPU (por ejemplo, 4 enteros dummy que representen AX, BX, CX, DX)
			int32_t registros[4];
			recv(socket_actual, registros, sizeof(registros), MSG_WAITALL);
			
			log_info(logger, "## Contexto Guardado para PID: %d (Mock)", pid);
			
			int32_t respuesta_ok = 0;
			send(socket_actual, &respuesta_ok, sizeof(int32_t), 0);
			break;
		}

		case OBTENER_CONTEXTO: {
			int32_t pid;
			recv(socket_actual, &pid, sizeof(int32_t), MSG_WAITALL);
			
			log_info(logger, "## Contexto Solicitado para PID: %d (Mock)", pid);
			
			int32_t registros_mock[4] = {1, 2, 3, 4};
			send(socket_actual, registros_mock, sizeof(registros_mock), 0);
			break;
		}

		/*case MENSAJE:
			recibir_mensaje(cliente_fd);
			break;

		case PAQUETE:
			lista = recibir_paquete(cliente_fd);
			log_info(logger, "Me llegaron los siguientes valores:\n");
			list_iterate(lista, (void*) iterator);
			break;*/

		case -1:
			log_error(logger, "el cliente se desconecto. Terminando servidor");
			close(socket_actual);
			free(cliente);
			return NULL;
		
		default:
			log_warning(logger,"Operacion desconocida. No quieras meter la pata");
			break;
		}
	}

	return NULL;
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

	err = getaddrinfo(ip, puerto, &hints, &server_info);

	if (err !=0){
        // gai_strerror te imprime exactamente por qué falló getaddrinfo
        fprintf(stderr, "Error en getaddrinfo: %s (IP: %s, Puerto: %s)\n", gai_strerror(err), ip, puerto);
        abort(); // O return -1, dependiendo de cómo manejes los errores
    }
	// Socket cliente.
	int socket_cliente;

	socket_cliente = socket(server_info->ai_family,
                            server_info->ai_socktype,
                            server_info->ai_protocol);

	if(socket_cliente == -1){
		 error_show("No se pudo crear socket del cliente");
		 freeaddrinfo(server_info); // Siempre liberar memoria antes de abortar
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
	log_info(logger,"Conexion creada");
    handshake_cliente(socket, logger);
	liberar_conexion(socket);

	return socket;
}