#include "utils.h"
#include <utils/hello.h>

int main(int argc, char* argv[]) {

saludar("memory_stick");

// valido parametros
// ./bin/memory_stick [Archivo Config] [Indice] [Tamaño]
if (argc != 4) {
    fprintf(stderr, "Uso: %s [Config] [Indice] [Tamaño]\n", argv[0]);
    return EXIT_FAILURE;
}

t_log* logger;
t_config* config;
t_config_memory_stick config_memory_stick;

void* memoria_principal;
char* ruta_config = argv[1];
int indice = atoi(argv[2]);
int tamano_memoria = atoi(argv[3]);
char puerto_escucha_str[16];
pthread_mutex_t mutex_memoria;

int conexion_kernel_memory;
pthread_t hilo_kernel_memory;

// log
logger = iniciar_logger("memory_stick.log", "MEMORY_STICK");

//config
config = iniciar_config(ruta_config);
log_info(logger,"Config creada con exito");
config_memory_stick = cargar_configuracion(config);
log_info(logger,"Config cargada con exito");

// calculo puerto de escucha sumando el indice al puerto base
int puerto_base = atoi(config_memory_stick.puerto_escucha);
sprintf(puerto_escucha_str, "%d", puerto_base + indice);
log_info(logger, "Memory Stick indice=%d, puerto=%s (base=%d)", indice, puerto_escucha_str, puerto_base);

// reservo con malloc() la cantidad de memoria
memoria_principal = malloc(tamano_memoria);
validar_recurso(memoria_principal, "Memoria Principal", "malloc");
memset(memoria_principal, 0, tamano_memoria); // limpiar basura
pthread_mutex_init(&mutex_memoria, NULL);
log_info(logger, "Memoria de %d bytes reservada", tamano_memoria);

// conexion con KERNEL MEMORY -- rol ciente
conexion_kernel_memory = crear_conexion(config_memory_stick.ip_kernel_memory, config_memory_stick.puerto_kernel_memory, logger);
log_info(logger, "Conexión creada con Kernel Memory");
    if (conexion_kernel_memory == -1) {
        log_error(logger, "No se pudo conectar a Kernel Memory");
        exit(EXIT_FAILURE);
    }

t_ms_identificacion identificacion = {
    .tamanio_bytes = (uint32_t) tamano_memoria,
    .puerto_cpus = (uint32_t) atoi(puerto_escucha_str)
};

if (!enviar_mensaje_memory_stick(
        conexion_kernel_memory,
        OPCODE_HANDSHAKE_MS,
        &identificacion,
        sizeof(identificacion))) {

    log_error(logger, "No se pudo enviar el handshake a Kernel Memory");
    exit(EXIT_FAILURE);
}

t_header respuesta_handshake;

if (!recibir_todo(
        conexion_kernel_memory,
        &respuesta_handshake,
        sizeof(respuesta_handshake)) ||
    respuesta_handshake.opcode != OPCODE_ACK ||
    respuesta_handshake.payload_size != 0) {

    log_error(logger, "Kernel Memory no confirmó el handshake");
    exit(EXIT_FAILURE);
}

log_info(logger, "## Conectado a Kernel Memory");
log_info(logger,
    "Identificación informada a Kernel Memory: %d bytes - Puerto CPUs: %u",
    tamano_memoria,
    identificacion.puerto_cpus);

t_hilo_kernel_memory_args* args_kernel_memory = malloc(sizeof(t_hilo_kernel_memory_args));
validar_recurso(args_kernel_memory, "Argumentos Kernel Memory", "malloc");
args_kernel_memory->socket_kernel_memory = conexion_kernel_memory;
args_kernel_memory->logger = logger;
args_kernel_memory->memoria_principal = memoria_principal;
args_kernel_memory->config = &config_memory_stick;
args_kernel_memory->tamano_memoria = tamano_memoria;
args_kernel_memory->mutex_memoria = &mutex_memoria;
int resultado_hilo_kernel_memory = pthread_create(
    &hilo_kernel_memory,
    NULL,
    atender_kernel_memory,
    (void*) args_kernel_memory
);
if (resultado_hilo_kernel_memory == 0) {
    pthread_detach(hilo_kernel_memory);
} else {
    log_error(logger, "No se pudo crear el hilo para atender Kernel Memory");
    free(args_kernel_memory);
    close(conexion_kernel_memory);
    exit(EXIT_FAILURE);
}

// escuchar conexiones de CPUs -- rol servidor
char* puerto_escucha = puerto_escucha_str;
int socket_servidor = crear_servidor(puerto_escucha, logger);
log_info(logger, "Memory Stick listo para recibir CPUs en puerto %s", puerto_escucha);

while (1) {
    int* socket_cpu = malloc(sizeof(int));
    *socket_cpu = accept(socket_servidor, NULL, NULL);
      
    if (*socket_cpu != -1) {
        log_info(logger, "Nueva CPU conectada");

        // argumentos para el hilo
        t_hilo_cpu_args* args = malloc(sizeof(t_hilo_cpu_args));
        args->socket_cliente = *socket_cpu;
        args->logger = logger;
        args->memoria_principal = memoria_principal;
        args->id_cpu[0] = '\0';
        args->config = &config_memory_stick;
        args->tamano_memoria = tamano_memoria;
        args->mutex_memoria = &mutex_memoria;

        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente_cpu, (void*)args);
        pthread_detach(thread);
        free(socket_cpu);
    }
    }

    // aca se llega con una señal de interrupción
    pthread_mutex_destroy(&mutex_memoria);
    free(memoria_principal);
    terminar_programa(conexion_kernel_memory, logger, config);
    log_info(logger,"Conexion terminada con Kernel Memory");
    return 0;

}
