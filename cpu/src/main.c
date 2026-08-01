#include "main.h"
#include <signal.h>

t_log* logger = NULL;

// ---------- Globals para el signal handler ----------
static t_log*        g_logger      = NULL;
static int           g_socket_km   = -1;
static int           g_socket_ks   = -1;
static t_list*       g_lista_ms    = NULL;
static t_config*     g_config      = NULL;
static int           g_pid         = -1;
static t_contexto_cpu g_contexto;
static int           g_tiene_contexto = 0;
static t_segmento*   g_tabla_segmentos   = NULL;
static uint32_t      g_cantidad_segmentos = 0;
static uint32_t      g_rr_indice_ms        = 0;

static void _cleanup_y_salir(int signum)
{
    if (g_tiene_contexto) {
        if (g_logger) {
            log_warning(g_logger, "Senal %d: guardando contexto de PID=%d antes de salir", signum, g_pid);
        }
        cpu_guardar_contexto(g_socket_km, g_pid, &g_contexto);
        cpu_devolver_proceso(g_socket_ks, g_pid, "EXIT");
    } else if (g_logger) {
        log_warning(g_logger, "Senal %d recibida. Limpiando y saliendo.", signum);
    } else {
        fprintf(stderr, "Senal %d recibida. Limpiando y saliendo.\n", signum);
    }

    if (g_tabla_segmentos) free(g_tabla_segmentos);
    if (g_lista_ms)   ms_destruir_lista(g_lista_ms);
    if (g_socket_ks >= 0) close(g_socket_ks);
    if (g_socket_km >= 0) close(g_socket_km);
    if (g_config)     config_destroy(g_config);
    if (g_logger)     log_destroy(g_logger);

    _exit(EXIT_SUCCESS);
}

int main(int argc, char* argv[])
{
    // ---------- Argumentos de linea de comandos ----------
    char* archivo_config = "cpu.config";
    char* cpu_id         = "CPU_0";

    if (argc >= 2) archivo_config = argv[1];
    if (argc >= 3) cpu_id         = argv[2];

    // ---------- Inicializacion ----------
    logger = iniciar_logger("cpu.log", cpu_id);
    if (logger == NULL) {
        fprintf(stderr, "Error: no se pudo crear el logger en 'cpu.log'\n");
        return EXIT_FAILURE;
    }
    g_logger = logger;
    signal(SIGINT,  _cleanup_y_salir);
    signal(SIGTERM, _cleanup_y_salir);

    t_config* config = iniciar_config(archivo_config);
    if (config == NULL) {
        log_error(logger, "No se pudo abrir el archivo de configuracion '%s'", archivo_config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    g_config = config;
    t_config_cpu config_cpu = cargar_configuracion(config);

    log_info(logger, "CPU %s iniciada correctamente", cpu_id);

    // ---------- Conexion a Kernel Memory ----------
    int socket_km = esperar_conexion_rango(
        config_cpu.ip_kernel_memory,
        config_cpu.puerto_kernel_memory,
        config_cpu.puerto_fin_kernel_memory,
        logger);

    if (socket_km == -1) {
        log_error(logger, "No se pudo conectar a Kernel Memory. Abortado.");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    g_socket_km = socket_km;

    if (cpu_handshake_km(socket_km, cpu_id) != 0) {
        close(socket_km);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // ---------- Conexion a Kernel Scheduler ----------
    int socket_ks = esperar_conexion_rango(
        config_cpu.ip_kernel_scheduler,
        config_cpu.puerto_kernel_scheduler,
        config_cpu.puerto_fin_kernel_scheduler,
        logger);

    if (socket_ks == -1) {
        log_error(logger, "No se pudo conectar a Kernel Scheduler. Abortado.");
        close(socket_km);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    g_socket_ks = socket_ks;

    if (cpu_handshake_ks(socket_ks, cpu_id) != 0) {
        close(socket_ks);
        close(socket_km);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // ---------- Memory Sticks iniciales ----------
    t_list* lista_ms = list_create();
    g_lista_ms = lista_ms;

    // Procesar NEW_MS_INFO que KM pudo haber enviado al conectarnos
    for (int i = 0; i < 10; i++) {
        if (cpu_procesar_nuevo_ms(socket_km, &lista_ms, cpu_id, logger) == -1) {
            log_error(logger, "Error procesando MS inicial");
            break;
        }
        usleep(100000);
    }

    // Si no se descubrieron MS via KM, intentamos el MS del archivo de config
    if (list_size(lista_ms) == 0) {
        log_info(logger, "No se recibieron MS via KM. Intentando MS de config...");
        int socket_ms_inicial = cpu_conectar_ms(
            config_cpu.ip_memory_stick,
            config_cpu.puerto_memory_stick,
            cpu_id,
            logger);
        if (socket_ms_inicial != -1) {
            t_ms_conexion* ms = malloc(sizeof(t_ms_conexion));
            ms->socket  = socket_ms_inicial;
            ms->base    = 0;
            ms->tamanio = 0;
            list_add(lista_ms, ms);
        }
    }

    log_info(logger, "Memory Sticks conectados: %d", list_size(lista_ms));

    // ---------- Bucle principal ----------
    saludar("cpu");

    int errores_consecutivos_km = 0;
    const int MAX_ERRORES_CONSECUTIVOS = 5;

    while (1) {
        // Esperar un PID del Kernel Scheduler
        int pid = cpu_recibir_proceso(socket_ks);
        if (pid == -1) {
            log_error(logger, "Kernel Scheduler desconectado. Finalizando.");
            break;
        }

        // Obtener contexto de Kernel Memory
        t_contexto_cpu contexto;
        if (cpu_obtener_contexto(socket_km, pid, &contexto) != 0) {
            log_error(logger, "Error obteniendo contexto para PID=%d", pid);
            errores_consecutivos_km++;
            if (errores_consecutivos_km >= MAX_ERRORES_CONSECUTIVOS) {
                log_error(logger, "%d errores consecutivos obteniendo contexto de KM. Abortando.", MAX_ERRORES_CONSECUTIVOS);
                break;
            }
            continue;
        }
        errores_consecutivos_km = 0;

        // Obtener tabla de segmentos del proceso
        t_segmento* tabla = NULL;
        uint32_t cantidad_segmentos = 0;
        if (cpu_obtener_tabla_segmentos(socket_km, pid, &tabla, &cantidad_segmentos) != 0) {
            log_warning(logger, "No se pudo obtener tabla de segmentos para PID=%d. MMU inactiva (MOV_IN/OUT/COPY_MEM fallaran).", pid);
            cantidad_segmentos = 0;
            tabla = NULL;
        }

        // Marcar contexto activo para el signal handler
        g_pid = pid;
        g_contexto = contexto;
        g_tiene_contexto = 1;
        g_tabla_segmentos = tabla;
        g_cantidad_segmentos = cantidad_segmentos;
        g_rr_indice_ms = 0;   // resetear round-robin per-proceso

        log_info(logger, "PID=%d recibido. PC=%d, segmentos=%u", pid, contexto.pc, cantidad_segmentos);

        // ---------- Ciclo de instruccion ----------
        while (1) {
            // --- Check Interrupt (no bloqueante) ---
            t_tipo_interrupcion tipo_int;
            int interr = cpu_check_interrupt(socket_ks, &tipo_int);

            if (interr == -1) {
                log_error(logger, "KS desconectado durante ejecucion");
                goto fin_ciclo;
            }

            if (interr == 1) {
                log_info(logger, "Interrupcion recibida: %d", tipo_int);
                cpu_guardar_contexto(socket_km, pid, &contexto);

                char motivo[32];
                if (tipo_int == INTERRUPT_QUANTUM)
                    strcpy(motivo, "INTERRUPT_QUANTUM");
                else if (tipo_int == INTERRUPT_PREEMPTION)
                    strcpy(motivo, "INTERRUPT_PREEMPTION");
                else
                    strcpy(motivo, "INTERRUPT_COMPACTATION");

                cpu_devolver_proceso(socket_ks, pid, motivo);
                break;
            }

            // --- Fetch instruccion ---
            char* instruccion = NULL;
            uint32_t pc_fetch = contexto.pc;
            log_info(logger, "## PID: %d - PC antes de FETCH: %u", pid, pc_fetch);
            if (cpu_fetch_instruccion(socket_km, pid, pc_fetch, &instruccion) != 0) {
                log_error(logger, "Error en fetch de instruccion");
                break;
            }

            contexto.pc++;
            g_contexto = contexto;
            log_info(logger, "## PID: %d - PC despues del incremento: %u", pid, contexto.pc);

            log_info(logger, "PID=%d PC=%u Instruccion: %s", pid, pc_fetch, instruccion);

            // --- Procesar NEW_MS_INFO si llega en el socket de KM ---
            cpu_procesar_nuevo_ms(socket_km, &lista_ms, cpu_id, logger);

            // --- Decode + Execute ---
            t_ejecucion ejec = {
                .socket_ks         = socket_ks,
                .socket_km         = socket_km,
                .pid               = pid,
                .logger            = logger,
                .lista_ms          = lista_ms,
                .tabla_segmentos   = g_tabla_segmentos,
                .cantidad_segmentos = g_cantidad_segmentos,
                .segment_max_size  = (uint32_t) config_cpu.segment_max_size,
                .rr_indice_ms      = g_rr_indice_ms
            };

            t_resultado_instruccion r = decodificar_y_ejecutar(instruccion, &contexto, &ejec);
            g_contexto = contexto;
            free(instruccion);

            if (r == R_CONTINUAR) {
                // El PC ya fue incrementado inmediatamente despues del FETCH.
            } else if (r == R_JUMP) {
                // El PC ya quedó seteado por la instrucción
            } else if (r == R_ERROR) {
                log_error(logger, "Error ejecutando instruccion en PID=%d. Guardando y devolviendo a KS.", pid);
                cpu_guardar_contexto(socket_km, pid, &contexto);
                cpu_devolver_proceso(socket_ks, pid, "EXIT");
                break;
            } else {
                // R_SYSCALL o R_EXIT — ya se mandaron los mensajes correspondientes
                break;
            }

            // Verificar nuevos MS periodicamente
            cpu_procesar_nuevo_ms(socket_km, &lista_ms, cpu_id, logger);
        }

        fin_ciclo:
        g_tiene_contexto = 0;
        g_pid = -1;
        if (g_tabla_segmentos) {
            free(g_tabla_segmentos);
            g_tabla_segmentos = NULL;
        }
        g_cantidad_segmentos = 0;
        g_rr_indice_ms = 0;
    }

    // ---------- Limpieza ----------
    g_tiene_contexto = 0;
    if (g_tabla_segmentos) free(g_tabla_segmentos);
    ms_destruir_lista(lista_ms);
    close(socket_ks);
    close(socket_km);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}

t_config_cpu cargar_configuracion(t_config* config)
{
    t_config_cpu cfg;

    cfg.ip_kernel_memory        = config_get_string_value(config, "KERNEL_MEMORY_IP");
    cfg.puerto_kernel_memory    = config_get_string_value(config, "KERNEL_MEMORY_PUERTO");
    cfg.puerto_fin_kernel_memory = config_get_string_value(config, "KERNEL_MEMORY_PUERTO_FIN");
    cfg.ip_kernel_scheduler     = config_get_string_value(config, "KERNEL_SCHEDULER_IP");
    cfg.puerto_kernel_scheduler = config_get_string_value(config, "KERNEL_SCHEDULER_PUERTO");
    cfg.puerto_fin_kernel_scheduler = config_get_string_value(config, "KERNEL_SCHEDULER_PUERTO_FIN");
    cfg.ip_memory_stick         = config_get_string_value(config, "MEMORY_STICK_IP");
    cfg.puerto_memory_stick     = config_get_string_value(config, "MEMORY_STICK_PUERTO");
    cfg.puerto_fin_memory_stick = config_get_string_value(config, "MEMORY_STICK_PUERTO_FIN");
    cfg.segment_max_size        = config_get_int_value(config, "SEGMENT_MAX_SIZE");

    return cfg;
}
