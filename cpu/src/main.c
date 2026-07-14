#include "main.h"

t_log* logger = NULL;

int main(int argc, char* argv[])
{
    // ---------- Argumentos de linea de comandos ----------
    char* archivo_config = "cpu.config";
    char* cpu_id         = "CPU_0";

    if (argc >= 2) archivo_config = argv[1];
    if (argc >= 3) cpu_id         = argv[2];

    // ---------- Inicializacion ----------
    logger = iniciar_logger("cpu.log", cpu_id);
    t_config* config = iniciar_config(archivo_config);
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

    if (cpu_handshake_ks(socket_ks, cpu_id) != 0) {
        close(socket_ks);
        close(socket_km);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // ---------- Memory Sticks iniciales ----------
    t_list* lista_ms = list_create();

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
            ms->tamanio = 0;
            list_add(lista_ms, ms);
        }
    }

    log_info(logger, "Memory Sticks conectados: %d", list_size(lista_ms));

    // ---------- Bucle principal ----------
    saludar("cpu");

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
            continue;
        }

        log_info(logger, "PID=%d recibido. PC=%d", pid, contexto.pc);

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
            if (cpu_fetch_instruccion(socket_km, pid, contexto.pc, &instruccion) != 0) {
                log_error(logger, "Error en fetch de instruccion");
                break;
            }

            log_info(logger, "PID=%d PC=%d Instruccion: %s", pid, contexto.pc, instruccion);

            // --- Procesar NEW_MS_INFO si llega en el socket de KM ---
            cpu_procesar_nuevo_ms(socket_km, &lista_ms, cpu_id, logger);

            // --- Decode + Execute ---
            t_ejecucion ejec = {
                .socket_ks = socket_ks,
                .socket_km = socket_km,
                .pid       = pid,
                .logger    = logger,
                .lista_ms  = lista_ms
            };

            t_resultado_instruccion r = decodificar_y_ejecutar(instruccion, &contexto, &ejec);
            free(instruccion);

            if (r == R_CONTINUAR) {
                contexto.pc++;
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

        fin_ciclo:;
    }

    // ---------- Limpieza ----------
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

    return cfg;
}
