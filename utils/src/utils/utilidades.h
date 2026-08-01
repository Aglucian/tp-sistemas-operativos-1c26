#ifndef UTILIDADES_H_
#define UTILIDADES_H_

// =============================================================================
//  DEPRECADO — usar <utils/comunicacion_utils.h> en su lugar.
//  Se mantienen wrappers minimos para no romper kernel_memory ni kernel_scheduler.
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include <commons/collections/list.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <commons/bitarray.h>

int inicializarPuerto(char* puerto);
int escucharPuerto(int puerto);

#endif /*UTILIDADES_H_*/

