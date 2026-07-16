#ifndef OPERACIONES_MEMORIA_H_
#define OPERACIONES_MEMORIA_H_

#include "utils/utilidades.h"

extern t_log* logger;
extern t_config* aConfig;

t_list* obtener_lista_instrucciones(char* path_relativo);
int mock_obtener_espacio_libre(void);
int mock_operacion_memoria(int pid, char* tipo_operacion, int direccion_fisica, int tamano);

#endif