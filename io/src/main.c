#include "main.h"
#include "io_protocol.h"
#include <utils/socket.h>
#include <signal.h>

t_config* aConfig;
t_log* logger;
int socket_ks;
volatile bool keep_running = true;

void signal_handler(int signum) {
    (void)signum;
    keep_running = false;
    if (socket_ks > 0) {
        cerrar_conexion(socket_ks);
    }
    if (logger) {
        log_destroy(logger);
    }
    if (aConfig) {
        config_destroy(aConfig);
    }
    exit(0);
}

bool validar_tipo_io(char* tipo) {
    return strcmp(tipo, "STDIN") == 0 ||
           strcmp(tipo, "STDOUT") == 0 ||
           strcmp(tipo, "SLEEP") == 0;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Uso: %s <STDIN|STDOUT|SLEEP>\n", argv[0]);
        return 1;
    }

    char* tipo_io = argv[1];
    if (!validar_tipo_io(tipo_io)) {
        fprintf(stderr, "Tipo invalido: %s (debe ser STDIN, STDOUT o SLEEP)\n", tipo_io);
        return 1;
    }

    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    logger = log_create("tp_requiemSO.log", "log_IO", 1, LOG_LEVEL_INFO);
    if (!logger) {
        fprintf(stderr, "Error al crear logger\n");
        return 1;
    }
    log_info(logger, "Se ha creado el log exitosamente");

    char* config_path = (argc >= 3) ? argv[2] : "io.config";
    aConfig = config_create(config_path);
    if (!aConfig) {
        log_error(logger, "Error al crear config desde %s", config_path);
        log_destroy(logger);
        return 1;
    }
    log_info(logger, "Archivo de config cargado desde %s", config_path);

    char* ip_ks = config_get_string_value(aConfig, "KERNEL_SCHEDULER_IP");
    char* puerto_ks = config_get_string_value(aConfig, "KERNEL_SCHEDULER_PUERTO");

    if (!ip_ks || !puerto_ks) {
        log_error(logger, "Config invalida: IP o PUERTO faltante");
        config_destroy(aConfig);
        log_destroy(logger);
        return 1;
    }

    socket_ks = crear_conexion(ip_ks, puerto_ks, logger);
    if (socket_ks <= 0) {
        log_error(logger, "Error al conectar con Kernel Scheduler en %s:%s", ip_ks, puerto_ks);
        config_destroy(aConfig);
        log_destroy(logger);
        return 1;
    }
    log_info(logger, "Conectado a Kernel Scheduler en %s:%s", ip_ks, puerto_ks);

    t_io_identificacion identificacion;
    memset(&identificacion, 0, sizeof(identificacion));
    strncpy(identificacion.tipo, tipo_io, MAX_IO_TYPE_LEN - 1);

    if (handshake_client(socket_ks, OP_HANDSHAKE_IO, &identificacion, sizeof(identificacion), logger) != 0) {
        log_error(logger, "Handshake con Kernel Scheduler fallo");
        cerrar_conexion(socket_ks);
        config_destroy(aConfig);
        log_destroy(logger);
        return 1;
    }
    log_info(logger, "Handshake con Kernel Scheduler exitoso (tipo: %s)", tipo_io);

    log_info(logger, "IO listo esperando pedidos...");

    while (keep_running) {
        uint32_t opcode;
        void* payload;
        uint32_t payload_size;

        int result = recibir_mensaje(socket_ks, &opcode, &payload, &payload_size);
        if (result <= 0) {
            if (keep_running) {
                log_warning(logger, "Conexion con Kernel Scheduler perdida");
            }
            break;
        }

        switch (opcode) {
            case OPCODE_IO_STDIN:
                io_atender_stdin(socket_ks, payload);
                break;
            case OPCODE_IO_STDOUT:
                io_atender_stdout(socket_ks, payload);
                break;
            case OPCODE_IO_SLEEP:
                io_atender_sleep(socket_ks, payload);
                break;
            default:
                log_warning(logger, "Opcode desconocido: %u", opcode);
                break;
        }

        if (payload) {
            free(payload);
        }
    }

    cerrar_conexion(socket_ks);
    config_destroy(aConfig);
    log_destroy(logger);

    return 0;
}
