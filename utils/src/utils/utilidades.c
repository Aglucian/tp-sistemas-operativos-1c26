#include "utilidades.h"
#include "socket.h"

// =============================================================================
//  DEPRECADO — wrappers que delegan a comunicacion_utils.
//  Migrar a crear_servidor() y al accept dentro de aceptar_clientes().
// =============================================================================

int inicializarPuerto(char* puerto) {
    return crear_servidor(puerto, NULL);
}

int escucharPuerto(int puerto) {
    return accept(puerto, NULL, NULL);
}
