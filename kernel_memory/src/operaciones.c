#include "operaciones.h"

t_list* obtener_lista_instrucciones(char* path_relativo) {
    
    char* path_base = config_get_string_value(aConfig, "SCRIPTS_BASEPATH");
    
    char* path_absoluto = string_from_format("%s/%s", path_base, path_relativo);
    
    FILE* archivo = fopen(path_absoluto, "r");
    if (archivo == NULL) {
        log_error(logger, "No se pudo abrir el archivo de pseudocódigo en: %s", path_absoluto);
        free(path_absoluto);
        return NULL;
    }

    t_list* lista_instrucciones = list_create();

    char* linea = NULL;
    size_t len = 0;
    ssize_t read;

    while ((read = getline(&linea, &len, archivo)) != -1) {
        
        if (read > 0 && linea[read - 1] == '\n') {
            linea[read - 1] = '\0';
        }
        
        if (strlen(linea) > 0) {
            char* instruccion = string_duplicate(linea);
            list_add(lista_instrucciones, instruccion);
        }
    }

    
    free(linea);
    fclose(archivo);
    free(path_absoluto);

    return lista_instrucciones;
}

int mock_obtener_espacio_libre(void) {
    int espacio_simulado = 4096;
    
    log_info(logger, "Espacio libre %d", espacio_simulado);
    
    return espacio_simulado;
}

int mock_operacion_memoria() {
    log_info(logger, "Se realizo la operacion correctamente");
    return 1; 
}