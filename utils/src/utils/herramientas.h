#ifndef HERRAMIENTAS_H_
#define HERRAMIENTAS_H_

#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/socket.h>



t_log* iniciar_logger(char*, char*);
t_config* iniciar_config(char*);
void terminar_programa(int conexion, t_log*, t_config*);
void validar_recurso(void*, const char*, const char*);


#endif /* HERRAMIENTAS_H_ */