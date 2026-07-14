#ifndef OPERACIONES_MEMORIA_H_
#define OPERACIONES_MEMORIA_H_

#include "utils/utilidades.h"

extern t_log* logger;
extern t_config* aConfig;

char* obtener_instruccion_por_pc(int32_t pid, int32_t pc);
int mock_obtener_espacio_libre(void);
int mock_operacion_memoria(int pid, char* tipo_operacion, int direccion_fisica, int tamano);
void mock_obtener_contexto(int32_t pid, int32_t registros_salida[4]);
int32_t mock_guardar_contexto(int32_t pid, int32_t registros[4]);
int32_t mock_escribir_memoria(int32_t pid, int32_t direccion_logica, int32_t tamanio);
int32_t mock_leer_memoria(int32_t pid, int32_t direccion_logica, int32_t tamanio, char** datos_salida);

#endif