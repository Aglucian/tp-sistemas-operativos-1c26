#include "operaciones.h"

// ==========================================
// OPERACIONES DE INSTRUCCIONES
// ==========================================
char* obtener_instruccion_por_pc(int32_t pid, int32_t pc) {
    log_info(logger, "## PID: %d - Obtener instrucción - PC: %d", pid, pc);

    // MOCK: En el TP real vas a tener que buscar el Path del archivo asociado a este PID.
    // Por ahora, vamos a simular que lo abrimos. 
    // Acá iría: FILE* archivo = fopen(path_del_pid, "r");
    
    char instruccion_leida[64] = "EXIT"; // Valor por defecto si el PC se pasa de largo
    
    // Simulación de lectura lógica según tu código anterior:
    if (pc == 0) strcpy(instruccion_leida, "SET AX 10");
    else if (pc == 1) strcpy(instruccion_leida, "SUM AX BX");

    // Log obligatorio
    log_info(logger, "## PID: %d - Obtener instrucción: %d - Instrucción: %s", pid, pc, instruccion_leida);

    // Retornamos un duplicado en memoria dinámica para que comunicacion.c pueda enviarlo y luego hacerle free()
    return string_duplicate(instruccion_leida);
}

// ==========================================
// OPERACIONES DE MEMORIA (MOCK)
// ==========================================
int32_t mock_leer_memoria(int32_t pid, int32_t direccion_logica, int32_t tamanio, char** datos_salida) {
    // Por ahora direccion fisica es un mock (podría ser igual a la lógica para probar)
    int32_t dir_fisica_mock = direccion_logica; 

    // Log obligatorio
    log_info(logger, "## PID: %d - LEER - Dir. Física: %d - Tamaño: %d", pid, dir_fisica_mock, tamanio);
    
    // Generamos los datos mockeados ('A') y se los pasamos al puntero doble
    *datos_salida = malloc(tamanio);
    memset(*datos_salida, 'A', tamanio);
    
    return 0; // Código OK
}

int32_t mock_escribir_memoria(int32_t pid, int32_t direccion_logica, int32_t tamanio) {
    int32_t dir_fisica_mock = direccion_logica; 

    // Log obligatorio
    log_info(logger, "## PID: %d - ESCRIBIR - Dir. Física: %d - Tamaño: %d", pid, dir_fisica_mock, tamanio);

    return 0;
}

int32_t mock_guardar_contexto(int32_t pid, int32_t registros[4]) {
    // Acá en el futuro actualizarías la estructura administrativa del PID
    log_info(logger, "## Contexto Guardado para PID: %d (Mock)", pid);
    return 0; 
}

void mock_obtener_contexto(int32_t pid, int32_t registros_salida[4]) {
    log_info(logger, "## Contexto Solicitado para PID: %d (Mock)", pid);
    
    // Cargamos los registros con valores dummy
    registros_salida[0] = 1;
    registros_salida[1] = 2;
    registros_salida[2] = 3;
    registros_salida[3] = 4;
}