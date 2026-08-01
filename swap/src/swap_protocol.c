#include "main.h"
#include <commons/log.h>
#include <string.h>

#define OP_SWAP_SUSPEND           0x0601
#define OP_SWAP_SUSPEND_ACK       0x0602
#define OP_SWAP_UNSUSPEND         0x0603
#define OP_SWAP_UNSUSPEND_RESULT  0x0604
#define OP_SWAP_FREE              0x0605
#define OP_SWAP_FREE_ACK          0x0606

typedef struct {
    uint32_t pid;
    uint32_t tamanio;
    uint32_t datos[];
} __attribute__((packed)) t_suspend_request;

typedef struct {
    uint32_t pid;
    uint8_t  exito;
} __attribute__((packed)) t_suspend_ack;

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_unsuspend_request;

typedef struct {
    uint32_t pid;
    uint8_t  exito;
    uint32_t tamanio;
    uint32_t datos[];
} __attribute__((packed)) t_unsuspend_result;

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_free_request;

typedef struct {
    uint32_t pid;
    uint8_t  exito;
} __attribute__((packed)) t_free_ack;

extern t_swap_state* g_swap_state;
extern t_log*        logger;

//Asigna bloques al pid con los datos recibidos y responde con OP_SWAP_SUSPEND_ACK.
void swap_atender_suspend(int socket_km, uint32_t pid, uint32_t tamanio, void* datos)
{
    if (g_swap_state == NULL || datos == NULL) return;

    int resultado = swap_asignar_bloque(g_swap_state, pid, tamanio, datos);

    if (resultado == 0) {
        log_info(logger, "## PID: %u - Ingresado a SWAP - Tamaño: %u bytes", pid, tamanio);
    } else {
        log_error(logger, "## PID: %u - No se pudo suspender: SWAP sin espacio", pid);
    }

    t_suspend_ack respuesta = { .pid = pid, .exito = (resultado == 0) ? 1 : 0 };
    enviar_mensaje(socket_km, OP_SWAP_SUSPEND_ACK, &respuesta, sizeof(respuesta));
}

//Lee los datos del pid desde swap y responde con OP_SWAP_UNSUSPEND_RESULT.
void swap_atender_unsuspend(int socket_km, uint32_t pid)
{
    if (g_swap_state == NULL) return;

    void*  datos     = NULL;
    uint32_t tamanio = 0;
    int resultado = swap_leer_pid(g_swap_state, pid, &datos, &tamanio);

    if (resultado != 0 || datos == NULL) {
        log_error(logger, "## PID: %u - No se encontró en SWAP para des-suspender", pid);
        t_unsuspend_result error = { .pid = pid, .exito = 0, .tamanio = 0 };
        enviar_mensaje(socket_km, OP_SWAP_UNSUSPEND_RESULT, &error, sizeof(error));
        return;
    }

    log_info(logger, "## PID: %u - Recuperado de SWAP - Tamaño: %u bytes", pid, tamanio);

    size_t payload_size = sizeof(t_unsuspend_result) + (size_t) tamanio;
    t_unsuspend_result* respuesta = malloc(payload_size);
    respuesta->pid     = pid;
    respuesta->exito   = 1;
    respuesta->tamanio = tamanio;
    memcpy(respuesta->datos, datos, tamanio);

    enviar_mensaje(socket_km, OP_SWAP_UNSUSPEND_RESULT, respuesta, payload_size);

    free(datos);
    free(respuesta);
}

//Libera todos los bloques del pid y responde con OP_SWAP_FREE_ACK.
void swap_atender_free(int socket_km, uint32_t pid)
{
    if (g_swap_state == NULL) return;

    int resultado = swap_liberar_pid(g_swap_state, pid);

    if (resultado == 0) {
        log_info(logger, "## PID: %u - Bloques liberados de SWAP", pid);
    } else {
        log_warning(logger, "## PID: %u - No tenía bloques en SWAP para liberar", pid);
    }

    t_free_ack respuesta = { .pid = pid, .exito = (resultado == 0) ? 1 : 0 };
    enviar_mensaje(socket_km, OP_SWAP_FREE_ACK, &respuesta, sizeof(respuesta));
}

//Loop principal: recibe opcodes de KM y dispatcha a los handlers correspondientes.
void* swap_loop_servicio(void* arg)
{
    int socket_km = (int)(intptr_t) arg;

    while (1) {
        uint32_t opcode, payload_size;
        void*    payload = NULL;

        if (recibir_mensaje(socket_km, &opcode, &payload, &payload_size) <= 0) {
            log_warning(logger, "SWAP: KM desconectado o error recibiendo mensaje");
            break;
        }

        switch (opcode) {
            case OP_SWAP_SUSPEND: {
                if (payload_size < sizeof(t_suspend_request)) {
                    log_warning(logger, "SWAP_SUSPEND: payload demasiado chico");
                    break;
                }
                t_suspend_request* req = (t_suspend_request*) payload;
                uint32_t pid     = req->pid;
                uint32_t tamanio = req->tamanio;
                void* datos = (payload_size > sizeof(t_suspend_request))
                                  ? (void*) req->datos : NULL;
                swap_atender_suspend(socket_km, pid, tamanio, datos);
                break;
            }
            case OP_SWAP_UNSUSPEND: {
                if (payload_size < sizeof(t_unsuspend_request)) {
                    log_warning(logger, "SWAP_UNSUSPEND: payload demasiado chico");
                    break;
                }
                t_unsuspend_request* req = (t_unsuspend_request*) payload;
                swap_atender_unsuspend(socket_km, req->pid);
                break;
            }
            case OP_SWAP_FREE: {
                if (payload_size < sizeof(t_free_request)) {
                    log_warning(logger, "SWAP_FREE: payload demasiado chico");
                    break;
                }
                t_free_request* req = (t_free_request*) payload;
                swap_atender_free(socket_km, req->pid);
                break;
            }
            default:
                log_warning(logger, "SWAP: opcode desconocido 0x%04X", opcode);
                break;
        }

        free(payload);
    }

    return NULL;
}
