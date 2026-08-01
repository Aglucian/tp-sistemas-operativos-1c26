#ifndef IO_PROTOCOL_H_
#define IO_PROTOCOL_H_

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>

#define OP_HANDSHAKE_IO          0x0004

#define OPCODE_IO_STDIN          0x0701
#define OPCODE_IO_STDIN_RSP      0x0702
#define OPCODE_IO_STDOUT         0x0703
#define OPCODE_IO_SLEEP          0x0704

#define MAX_IO_TYPE_LEN          16
#define STDIN_TIMEOUT_SECS       5

typedef struct {
    char tipo[MAX_IO_TYPE_LEN];
} __attribute__((packed)) t_io_identificacion;

typedef struct {
    uint32_t pid;
    uint32_t tamanio_a_leer;
} __attribute__((packed)) t_io_stdin;

typedef struct {
    uint32_t tamanio_leido;
    uint8_t datos[];
} __attribute__((packed)) t_io_stdin_respuesta;

typedef struct {
    uint32_t pid;
    uint32_t tamanio;
    uint8_t datos[];
} __attribute__((packed)) t_io_stdout;

typedef struct {
    uint32_t pid;
    uint32_t tiempo_ms;
} __attribute__((packed)) t_io_sleep;

void io_atender_stdin(int socket, void* payload);
void io_atender_stdout(int socket, void* payload);
void io_atender_sleep(int socket, void* payload);

#endif
