#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <sys/types.h>    // Definiciones de tipos de datos de sistema
#include <sys/socket.h>   // Funciones y estructuras principales de sockets
#include <netdb.h>         // Definición de addrinfo y getaddrinfo()
#include <unistd.h>
#include <commons/collections/list.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <commons/bitarray.h>


int inicializarPuerto(char *puerto);
int escucharPuerto(int puerto);



