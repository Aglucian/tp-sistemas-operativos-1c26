#include "herramientas.h"
#include "comunicacion_utils.h"
#include <stdio.h>
#include <stdlib.h>

t_log* iniciar_logger(char* ruta, char* modulo)
{
	t_log* nuevo_logger = log_create(ruta, modulo, true, LOG_LEVEL_INFO);

	if (nuevo_logger == NULL) {
        perror("Error: No se pudo crear el archivo de LOG");
        return NULL;
    }
	log_info(nuevo_logger, "Se ha creado el log exitosamente");
	return nuevo_logger;
}

t_config* iniciar_config(char* ruta)
{
	t_config* nuevo_config = config_create(ruta);

	if (nuevo_config == NULL) {
		fprintf(stderr, "Error: no se pudo abrir el archivo de configuracion '%s'\n", ruta);
	}
	return nuevo_config;
}

void terminar_programa(int conexion, t_log* logger, t_config* config)
{
	cerrar_conexion(conexion);
	log_destroy(logger);
	config_destroy(config);
}

//Valida las configuraciones si una esta mal aborta  la ejecucion. 
void validar_recurso(void* recurso, const char* nombre, const char* tipo) {
    if (recurso == NULL) {
        fprintf(stderr, "Error al crear %s: %s\n", tipo, nombre);
        abort();
    }
}