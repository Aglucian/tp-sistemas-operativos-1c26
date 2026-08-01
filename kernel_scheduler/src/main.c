#include "main.h"
#include "planificacion.h"
#include "comunicacion.h"
#include <signal.h>

// Logs
t_log* logger;

//config
t_config* config;
t_config_kernel_scheduler config_kernel_scheduler;

// Colas
t_list* cola_new,* cola_ready,* cola_exec,* cola_block,* cola_susp_block,* cola_susp_ready;
t_list** colas_ready_multinivel;
t_list* cpus;
t_list* ios;
t_list* mutexes;
t_list* cola_espera_io;
t_list* cola_procesos_esperando_hijo;

// Semaforos
pthread_mutex_t mutex_cola_new = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_cola_ready = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_cola_exec = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_cola_block = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_cola_susp_block = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_cola_susp_ready = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_init_procesos = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t* mutex_cola_ready_multinivel;
pthread_mutex_t mutex_cpus = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_kernel_memory = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_ios = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_mutexes = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_cola_espera_io = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_planificacion = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_cola_esperando_hijo = PTHREAD_MUTEX_INITIALIZER;

sem_t sem_procesos_en_new;
sem_t sem_procesos_en_ready;
sem_t sem_cpus_disponibles;
sem_t sem_respuesta_memoria;
sem_t sem_cpus_desalojadas;
sem_t sem_compactacion_finalizada;

//Conexiones
int conexion_kernel_memory;

// Variables
int init_procesos = 0;

int main(int argc, char* argv[]) {

    saludar("kernel_scheduler");

    // Logs
    logger = iniciar_logger("kernel_scheduler.log","kernel_scheduler");

    config = iniciar_config(argv[1]);
    config_kernel_scheduler = cargar_configuracion(config);

    // Colas
    cola_new = list_create();
    cola_ready = list_create();
    cola_exec = list_create();
    cola_block = list_create();
    cola_susp_block = list_create();
    cola_susp_ready = list_create();
    cola_espera_io = list_create();
    mutexes = list_create();
    cpus = list_create();
    ios = list_create();
    cola_procesos_esperando_hijo = list_create();
    colas_ready_multinivel = malloc(sizeof(t_list*) * config_kernel_scheduler.queues_quantity);
    mutex_cola_ready_multinivel = malloc(sizeof(pthread_mutex_t) * config_kernel_scheduler.queues_quantity);
    for (int i = 0; i < config_kernel_scheduler.queues_quantity; i++) {
        pthread_mutex_init(&mutex_cola_ready_multinivel[i], NULL);
        colas_ready_multinivel[i] = list_create();
    }

    //Conexiones
    conexion_kernel_memory = crear_conexion(config_kernel_scheduler.ip_kernel_memory, config_kernel_scheduler.puerto_kernel_memory, logger);
    if (conexion_kernel_memory == -1) {
        log_error(logger, "No se pudo conectar a Kernel Memory. Abortado.");
        return EXIT_FAILURE;
    }
    handshake_client(conexion_kernel_memory, OP_HANDSHAKE_KS, NULL, 0, logger);
    log_info(logger, "## Conectado a Kernel Memory");

    sem_init(&sem_procesos_en_new, 0, 0);
    sem_init(&sem_procesos_en_ready, 0, 0);
    sem_init(&sem_cpus_disponibles, 0, 0);
    sem_init(&sem_respuesta_memoria, 0, 0);
    sem_init(&sem_cpus_desalojadas, 0, 0);
    sem_init(&sem_compactacion_finalizada, 0, 0);

    pthread_t hilo_memoria;
    pthread_create(&hilo_memoria, NULL, escuchar_kernel_memory, NULL);

    pthread_t hilo_servidor_cpu;
    pthread_create(&hilo_servidor_cpu, NULL, servidor_cpu, NULL);

    pthread_t hilo_servidor_io;
    pthread_create(&hilo_servidor_io, NULL, servidor_io, NULL);

    crear_proceso(argv[2], 0, -1);

    pthread_t hilo_largo_plazo;
    pthread_create(&hilo_largo_plazo, NULL, planificador_largo_plazo, NULL);

    pthread_t hilo_corto_plazo;
    pthread_create(&hilo_corto_plazo, NULL, planificador_corto_plazo, NULL);

    pthread_join(hilo_largo_plazo, NULL);
    pthread_join(hilo_corto_plazo, NULL);
    pthread_join(hilo_servidor_cpu, NULL);

    return 0;
}

t_config_kernel_scheduler cargar_configuracion (t_config* config){
    t_config_kernel_scheduler config_kernel_scheduler;

    config_kernel_scheduler.ip_kernel_memory = config_get_string_value(config,"IP_KERNEL_MEMORY");
    config_kernel_scheduler.puerto_kernel_memory = config_get_string_value(config,"PUERTO_KERNEL_MEMORY");
    config_kernel_scheduler.puerto_io = config_get_string_value(config,"PUERTO_IO");
    config_kernel_scheduler.puerto_cpu = config_get_string_value(config,"PUERTO_CPU");
    config_kernel_scheduler.log_level = config_get_string_value(config,"LOG_LEVEL");
    config_kernel_scheduler.planification_algorithm = config_get_string_value(config,"PLANIFICATION_ALGORITHM");
    config_kernel_scheduler.queues_algorithms = config_get_array_value(config,"QUEUES_ALGORITHMS");
    config_kernel_scheduler.queues_quantity = 0;
    for (int i = 0; config_kernel_scheduler.queues_algorithms[i] != NULL; i++){
        config_kernel_scheduler.queues_quantity++;
    }
    config_kernel_scheduler.rr_quantum = config_get_int_value(config,"RR_QUANTUM");
    config_kernel_scheduler.queue_preemption = strcmp(config_get_string_value(config, "QUEUE_PREEMPTION"), "TRUE") == 0;
    config_kernel_scheduler.suspension_timeout = config_get_int_value(config,"SUSPENSION_TIMEOUT");

    return config_kernel_scheduler;
}