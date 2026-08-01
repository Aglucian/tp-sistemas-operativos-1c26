#include "io_protocol.h"
#include <utils/comunicacion_utils.h>
#include <sys/select.h>

extern t_log* logger;

void io_atender_stdin(int socket, void* payload) {
    t_io_stdin* req = (t_io_stdin*)payload;

    log_info(logger, "## (%d) - Inicia IO - Tipo: STDIN", req->pid);

    printf("Ingrese datos: ");
    fflush(stdout);

    char buffer[req->tamanio_a_leer + 1];
    memset(buffer, 0, sizeof(buffer));

    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    struct timeval tv = { .tv_sec = STDIN_TIMEOUT_SECS, .tv_usec = 0 };

    size_t leidos = 0;
    if (select(STDIN_FILENO + 1, &fds, NULL, NULL, &tv) > 0) {
        if (fgets(buffer, req->tamanio_a_leer + 1, stdin) != NULL) {
            leidos = strlen(buffer);
            if (leidos > 0 && buffer[leidos - 1] == '\n') {
                buffer[leidos - 1] = '\0';
                leidos--;
            }
        }
    } else {
        log_warning(logger, "STDIN timeout para PID %d", req->pid);
    }

    uint32_t total_size = sizeof(uint32_t) + leidos;
    void* buffer_respuesta = malloc(total_size);
    memcpy(buffer_respuesta, &leidos, sizeof(uint32_t));
    if (leidos > 0) {
        memcpy(buffer_respuesta + sizeof(uint32_t), buffer, leidos);
    }

    enviar_mensaje(socket, OPCODE_IO_STDIN_RSP, buffer_respuesta, total_size);

    free(buffer_respuesta);
    log_info(logger, "## (%d) - Fin IO", req->pid);
}

void io_atender_stdout(int socket, void* payload) {
    t_io_stdout* req = (t_io_stdout*)payload;

    log_info(logger, "## (%d) - Inicia IO - Tipo: STDOUT", req->pid);

    fwrite(req->datos, 1, req->tamanio, stdout);
    printf("\n");
    fflush(stdout);

    enviar_mensaje(socket, OPCODE_ACK, NULL, 0);
    log_info(logger, "## (%d) - Fin IO", req->pid);
}

void io_atender_sleep(int socket, void* payload) {
    t_io_sleep* req = (t_io_sleep*)payload;

    log_info(logger, "## (%d) - Inicia IO - Tipo: SLEEP", req->pid);

    usleep(req->tiempo_ms * 1000);

    enviar_mensaje(socket, OPCODE_ACK, NULL, 0);
    log_info(logger, "## (%d) - Fin IO", req->pid);
}
