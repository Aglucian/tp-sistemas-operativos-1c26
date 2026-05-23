#include "comunicacion.h"

void* atender_cliente_cpu(void* arg) {
    int socket_cpu_cliente = *((int*) arg);
    free(arg);

    int cod_op;
    
    // recv() es bloqueante, espera hasta que llegue un mensaje o se desconecte
    while (recv(socket_cpu_cliente, &cod_op, sizeof(int), MSG_WAITALL) > 0) {
        
        switch (cod_op) {
            
            case PEDIDO_INSTRUCCIONES: {
                break;
            }

            case PEDIDO_ESPACIO_LIBRE: {
                break;
            }

            case PEDIDO_LECTURA: {
                break;
            }

            case PEDIDO_ESCRITURA: {
                break;
            }
            case -1:
                log_error(logger, "La CPU se desconectó inesperadamente.");
                return NULL;

            default:
                log_warning(logger, "Operación desconocida: %d", cod_op);
                break;
        }
    }
    log_info(logger, "CPU desconectada.");
    close(socket_cpu_cliente);
    return NULL;
}

void* atender_cliente_memory_stick(void* arg) {
    int socket_memory_stick_cliente = *((int*) arg);
    int cod_op;
    free(arg);
    while (recv(socket_memory_stick_cliente, &cod_op, sizeof(int), MSG_WAITALL) > 0) {
        
        switch (cod_op) {
            
            case -1:
                log_error(logger, "La CPU se desconectó inesperadamente.");
                return NULL;

            default:
                log_warning(logger, "Operación desconocida: %d", cod_op);
                break;
        }
    }
    log_info(logger, "Memory Stick desconocido");
    close(socket_memory_stick_cliente);
    return NULL;
}