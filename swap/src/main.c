#include "main.h"
#include <utils/hello.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

#define OP_HANDSHAKE_SWAP  0x0006

t_log*        logger;
t_swap_state* g_swap_state = NULL;
t_config_swap g_config_swap;

//Signal handler: libera recursos del swap y sale.
static void _cleanup(int signum)
{
    if (logger) {
        log_info(logger, "Senal %d: cerrando swap", signum);
    }
    swap_destruir(g_swap_state);
    if (logger) log_destroy(logger);
    _exit(EXIT_SUCCESS);
}

//Inicializa SWAP, conecta a KM, hace handshake y entra al loop de servicio.
int main(int argc, char* argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Uso: %s [archivo_config]\n", argv[0]);
        return EXIT_FAILURE;
    }

    char* archivo_config = argv[1];

    logger = iniciar_logger("swap.log", "SWAP");
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el logger\n");
        return EXIT_FAILURE;
    }
    signal(SIGINT,  _cleanup);
    signal(SIGTERM, _cleanup);

    t_config* config = iniciar_config(archivo_config);
    if (config == NULL) {
        log_error(logger, "No se pudo abrir config '%s'", archivo_config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    g_config_swap = cargar_configuracion(config);
    log_info(logger, "Config cargada: KM=%s:%s, swap_file=%s, size=%d, block=%d",
             g_config_swap.ip_kernel_memory, g_config_swap.puerto_kernel_memory,
             g_config_swap.swap_file_path, g_config_swap.swap_file_size, g_config_swap.block_size);

    g_swap_state = swap_inicializar(&g_config_swap);
    if (g_swap_state == NULL) {
        log_error(logger, "No se pudo inicializar swap");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    int socket_km = crear_conexion(g_config_swap.ip_kernel_memory,
                                   g_config_swap.puerto_kernel_memory,
                                   logger);
    if (socket_km == -1) {
        log_error(logger, "No se pudo conectar a KM en %s:%s",
                  g_config_swap.ip_kernel_memory, g_config_swap.puerto_kernel_memory);
        swap_destruir(g_swap_state);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    log_info(logger, "Conectado a KM en %s:%s (FD=%d)",
             g_config_swap.ip_kernel_memory, g_config_swap.puerto_kernel_memory, socket_km);

    t_swap_identificacion ident = {
        .block_size = g_config_swap.block_size,
        .swap_size = g_config_swap.swap_file_size
    };
    if (handshake_client(socket_km, OP_HANDSHAKE_SWAP, &ident, sizeof(ident), logger) != 0) {
        log_error(logger, "Handshake con KM fallo");
        cerrar_conexion(socket_km);
        swap_destruir(g_swap_state);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    log_info(logger, "Handshake con KM OK");

    saludar("swap");

    swap_loop_servicio((void*)(intptr_t) socket_km);

    cerrar_conexion(socket_km);
    swap_destruir(g_swap_state);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
