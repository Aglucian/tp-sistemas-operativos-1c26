#include "utilidades.h"

struct addrinfo hints;
struct addrinfo *server_info;

int inicializarPuerto(char *puerto){
    int err;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    err = getaddrinfo(NULL, puerto, &hints, &server_info);

    int fd_escucha = socket(server_info->ai_family,
                            server_info->ai_socktype,
                            server_info->ai_protocol);

    err = setsockopt(fd_escucha, SOL_SOCKET, SO_REUSEPORT, &(int){1}, sizeof(int));

    err = bind(fd_escucha, server_info->ai_addr, server_info->ai_addrlen);

    err = listen(fd_escucha, SOMAXCONN);

    freeaddrinfo(server_info);

    return fd_escucha;
}

int escucharPuerto(int puerto){
    int fd_conexion = accept(puerto, NULL, NULL);
    return fd_conexion;
}