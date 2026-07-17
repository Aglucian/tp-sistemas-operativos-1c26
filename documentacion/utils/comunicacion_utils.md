# `comunicacion_utils` — Biblioteca de Comunicacion

> Unifica `socket.c`, `socket.h`, `utilidades.c` y `utilidades.h` en un solo par `.c/.h` con el protocolo documentado.

---

## 1. Protocolo

Todos los mensajes arrancan con un **header de 8 bytes**:

```c
typedef struct {
    uint32_t opcode;           // codigo de operacion
    uint32_t tamanio_payload;  // tamanio del cuerpo en bytes (sin contar el header)
} __attribute__((packed)) t_header;
```

**Flujo de envio:**
1. Se aloca un buffer de `sizeof(t_header) + tamanio_payload`
2. Se copia el header al inicio y el payload a continuacion
3. Se manda todo junto con `enviar_todo()`

**Flujo de recepcion:**
1. Se leen 8 bytes del header con `recibir_todo()`
2. Se aloca `tamanio_payload` bytes con `malloc()`
3. Se lee el payload con `recibir_todo()`
4. El caller es **responsable de hacer `free(*payload)`**

Orden de bytes: **little-endian** (nativo de x86), sin conversion.

---

## 2. Bajo Nivel — Transferencia Completa

### `enviar_todo`

```c
int enviar_todo(int socket, void* buffer, size_t tamanio);
```

Itera `send()` hasta mandar todo el buffer.  
**Retorna:** cantidad de bytes enviados. `<= 0` si hubo error o se corto la conexion.

### `recibir_todo`

```c
int recibir_todo(int socket, void* buffer, size_t tamanio);
```

Itera `recv()` con flag `MSG_WAITALL` hasta llenar el buffer.  
**Retorna:** cantidad de bytes recibidos. `0` si el peer cerro la conexion. `-1` si hubo error.

---

## 3. Mensajes con Header

### `enviar_mensaje`

```c
int enviar_mensaje(int socket, uint32_t opcode, void* payload, uint32_t tamanio_payload);
```

Arma el `t_header` + payload en un buffer temporal, llama a `enviar_todo`, libera el buffer.  
**Retorna:** lo mismo que `enviar_todo`.  
**Ejemplo:**

```c
t_contexto_cpu ctx = { .pc = 0, .ax = 5 };
enviar_mensaje(sock, OP_FETCH_INSTRUCTION, &ctx, sizeof(ctx));
```

### `recibir_mensaje`

```c
int recibir_mensaje(int socket, uint32_t* opcode, void** payload, uint32_t* tamanio_payload);
```

Lee el header, aloca el payload con `malloc`, lee los datos.  
**Retorna:** bytes leidos. `0` si se cerro la conexion. `-1` si hubo error.  
**Importante:** el caller debe hacer `free(*payload)` despues de usarlo.  
**Ejemplo:**

```c
uint32_t opcode, tamanio;
void*    payload;

if (recibir_mensaje(sock, &opcode, &payload, &tamanio) <= 0) {
    log_error(logger, "Se corto la comunicacion");
    return -1;
}

if (opcode == OP_ACK) {
    log_info(logger, "Recibido ACK");
}
free(payload);
```

---

## 4. Servidor

### `crear_servidor`

```c
int crear_servidor(char* puerto, t_log* logger);
```

Hace `socket() → setsockopt(SO_REUSEADDR) → bind → listen`.  
**Retorna:** fd del socket de escucha. Si algo falla, **aborta** el programa (porque sin servidor no se puede operar).

### `iniciar_servidor`

```c
void iniciar_servidor(char* puerto, char* tipo_conexion, t_log* logger,
                      pthread_t* hilo, manejador_conexion_t manejador);
```

Crea el servidor con `crear_servidor` y lanza un hilo con `aceptar_clientes()`.  
- `tipo_conexion`: etiqueta para logs (ej: `"CPU"`, `"KERNEL_SCHEDULER"`).  
- `manejador`: funcion que se ejecuta en un hilo nuevo por cada cliente aceptado.  
- `hilo`: identificador del hilo del accept loop, para despues hacerle `pthread_join` si se quiere.

**Ejemplo de uso:**

```c
void atender_cpu(int socket_cliente, t_log* logger) {
    while (1) {
        uint32_t opcode, tamanio;
        void* payload;
        if (recibir_mensaje(socket_cliente, &opcode, &payload, &tamanio) <= 0) break;
        // ... procesar mensaje ...
        free(payload);
    }
    close(socket_cliente);
}

int main() {
    pthread_t hilo_cpu;
    iniciar_servidor("8000", "CPU", logger, &hilo_cpu, atender_cpu);
    pthread_join(hilo_cpu, NULL);
}
```

### `aceptar_clientes`

```c
void* aceptar_clientes(void* parametros_void);
```

Loop infinito que hace:
1. `accept()` — espera un cliente
2. `handshake_servidor()` — valida el handshake
3. `pthread_create(manejador)` — dispara un hilo para atender al cliente
4. `pthread_detach` — el hilo se limpia solo al terminar

No se llama directo normalmente — lo usa `iniciar_servidor`.

### `handshake_servidor`

```c
int handshake_servidor(int socket_cliente, t_log* logger);
```

Recibe `recibir_mensaje`, valida que el opcode este en `[0x0001, 0x0006]` (handshakes conocidos). Responde `OP_ACK` o cierra.  
**Retorna:** `0` si handshake OK. `-1` si fallo (opcode desconocido o error de red).

---

## 5. Cliente

### `crear_conexion`

```c
int crear_conexion(char* ip, char* puerto, t_log* logger);
```

Hace `socket() → connect()`. Maneja errores de DNS y conexion.  
**Retorna:** fd del socket conectado. `-1` si no se pudo conectar.

### `buscar_puerto_en_rango`

```c
int buscar_puerto_en_rango(char* ip, char* puerto_desde, char* puerto_hasta, t_log* logger);
```

Itera desde `puerto_desde` hasta `puerto_hasta` llamando a `crear_conexion`. Se queda con el primero que responde.  
**Retorna:** fd del primer socket que conecto. `-1` si ningun puerto del rango respondio.

### `handshake_client`

```c
int handshake_client(int socket, uint32_t opcode_handshake,
                     void* identificacion, uint32_t tamanio_ident, t_log* logger);
```

Envia un `enviar_mensaje` con el opcode de handshake y la identificacion del modulo. Espera `OP_ACK` de vuelta.  
**Retorna:** `0` si el servidor respondio ACK. `-1` si rechazo o hubo error de red.  
**Ejemplo:**

```c
int sock = crear_conexion("127.0.0.1", "8000", logger);
t_cpu_identificacion ident = { .cpu_id = "CPU_0" };
if (handshake_client(sock, OP_HANDSHAKE_CPU_KM, &ident, sizeof(ident), logger) == 0) {
    log_info(logger, "Conectado y handshake OK");
}
```

---

## 6. Utilidades

### `cerrar_conexion`

```c
void cerrar_conexion(int socket);
```

Hace `close(socket)`. Un alias semantico para que quede claro que se esta cerrando una conexion.

---

## 7. Handshake — Opcodes

| Opcode | Nombre | Quien lo envia → a quien |
|--------|--------|--------------------------|
| `0x0001` | `OP_HANDSHAKE_KS` | Kernel Scheduler → Kernel Memory |
| `0x0002` | `OP_HANDSHAKE_CPU_KM` | CPU → Kernel Memory / Memory Stick |
| `0x0003` | `OP_HANDSHAKE_CPU_KS` | CPU → Kernel Scheduler |
| `0x0004` | `OP_HANDSHAKE_IO` | IO → Kernel Scheduler |
| `0x0005` | `OP_HANDSHAKE_MS` | Memory Stick → Kernel Memory |
| `0x0006` | `OP_HANDSHAKE_SWAP` | SWAP → Kernel Memory |
| `0x00FF` | `OP_ACK` | Confirmacion generica (respuesta a handshake) |

---

## 8. Migracion desde `socket.h` (protocolo viejo)

El `socket.h` viejo usaba:
- Handshake con numero magico `99` como `int32_t` suelto
- Opcodes como `int32_t` sin header ni tamanio de payload
- Funcion `iniciar_conexion` que **cerraba el socket** antes de devolverlo (bug)

### Tabla de equivalencias

| Funcion vieja (`socket.h`) | Reemplazo nuevo (`comunicacion_utils.h`) | Nota |
|----------------------------|------------------------------------------|------|
| `crear_servidor(puerto, logger)` | `crear_servidor(puerto, logger)` | Misma firma |
| `crear_conexion(ip, puerto, logger)` | `crear_conexion(ip, puerto, logger)` | Misma firma |
| `liberar_conexion(socket)` | `cerrar_conexion(socket)` | Solo cambio de nombre |
| `handshake_server(fd, logger)` | `handshake_servidor(fd, logger)` | Protocolo nuevo, no usa 99 |
| `handshake_cliente(fd, logger)` | `handshake_client(fd, opcode, ident, tam, logger)` | Protocolo nuevo, requiere opcode e identificacion |
| `recibir_operacion(fd)` | `recibir_mensaje(fd, &opcode, &payload, &tamanio)` | Recibe header + payload completo |
| `iniciar_servidor(...)` con `t_handler` | `iniciar_servidor(...)` con `manejador_conexion_t` | El handler ahora recibe `(int fd, t_log*)` y usa `recibir_mensaje` |
| `iniciar_conexion(ip, puerto, logger)` | `crear_conexion(ip, puerto, logger)` + `handshake_client(...)` | Se separa conexion de handshake |
| `inicializarPuerto(puerto)` | `crear_servidor(puerto, logger)` | De `utilidades.h`, migrar |
| `escucharPuerto(puerto)` | `accept()` dentro de `aceptar_clientes()` | De `utilidades.h`, migrar |

### Que hacen los wrappers hoy

Las funciones viejas en `socket.c` **siguen existiendo** como wrappers. Los modulos que todavia no migraron (kernel_memory, kernel_scheduler, memory_stick, swap, io) pueden seguir compilando sin cambios. Pero internamente:

- `crear_servidor` y `crear_conexion` ya redirigen a `comunicacion_utils.c`
- `handshake_server`, `handshake_cliente`, `recibir_operacion`, `atender_cliente`, `esperar_cliente` mantienen el protocolo viejo (magico 99, int32 suelto)
- `iniciar_conexion` fue **corregido**: ya no cierra el socket antes de devolverlo

Cuando un modulo migre al protocolo nuevo, debe:
1. Cambiar `#include <utils/socket.h>` por `#include <utils/comunicacion_utils.h>`
2. Usar `enviar_mensaje` / `recibir_mensaje` en vez de `recibir_operacion`
3. Usar `handshake_client` / `handshake_servidor` en vez de los handshakes viejos
4. Usar `manejador_conexion_t` en vez de `t_handler`

---

## 9. Cambio de comportamiento de `iniciar_config`

`utils/src/utils/herramientas.c::iniciar_config` cambió su comportamiento:

- **Antes**: hacía `abort()` con `printf("pincho config")` si el archivo no existía.
- **Ahora**: retorna `NULL` y loguea a `stderr`. Los callers deben validar el retorno.

Este cambio es retrocompatible a nivel binario (la firma no cambió: `t_config* iniciar_config(char*)`). Pero los callers que asumían que la función nunca retorna NULL ahora pueden recibir NULL y deben manejarlo.

### Modulos que deben validar el retorno

| Modulo | Estado |
|---|---|
| `cpu/src/main.c` | ✅ Actualizado |
| `kernel_memory/src/main.c` | ⏳ Pendiente |
| `kernel_scheduler/src/main.c` | ⏳ Pendiente |
| `memory_stick/src/main.c` | ⏳ Pendiente |
| `swap/src/main.c` | ⏳ Pendiente |
| `io/src/main.c` | ⏳ Pendiente |

### Patron de uso correcto

```c
t_config* config = iniciar_config(ruta);
if (config == NULL) {
    // Manejar error: loguear, abortar, etc.
}
```
