# Módulo Memory Stick — Funcionamiento y Estado

> Documentación técnica del módulo Memory Stick. Describe la implementación actual, su interacción con los demás módulos y lo que falta para completarlo.

---

## 1. Funcionamiento interno

### 1.1 Inicialización (`main.c`)

1. **Parseo de argumentos de línea de comandos**: `[Archivo Config] [Tamaño]`. Requiere ambos argumentos; aborta con `EXIT_FAILURE` si falta alguno.

2. **Creación del logger** (`memory_stick.log`).

3. **Carga de configuración** desde el archivo pasado por argv[1].

4. **Reserva de memoria principal**:
   - `malloc(tamano_memoria)` para reservar el buffer lineal de memoria.
   - `memset(memoria_principal, 0, tamano_memoria)` para limpiar basura.
   - `pthread_mutex_init(&mutex_memoria, NULL)` para proteger accesos concurrentes.
   - El mutex es **crítico**: dos hilos (CPU y KM) pueden estar leyendo/escribiendo al mismo tiempo.

5. **Conexión a Kernel Memory** (rol cliente):
   - `crear_conexion(IP_KERNEL_MEMORY, PUERTO_KERNEL_MEMORY)`.
   - `handshake_cliente(...)` con magic 99 (legacy, ver [sección 2.2](#22-ms-↔-kernel-memory)).
   - Envía `int32_t tamano_memory_stick` para que KM sepa el tamaño.
   - Crea hilo `atender_kernel_memory` (detached).

6. **Server para CPUs** (rol servidor):
   - `crear_servidor(PUERTO, logger)` en `PUERTO` del config.
   - Loop infinito con `accept()` + `handshake_server()` + `recv(id_cpu)`.
   - Por cada CPU, crea hilo `atender_cliente_cpu` (detached).

7. **Cleanup** (alcanzable solo si el loop se rompe):
   - `pthread_mutex_destroy`, `free(memoria_principal)`, `terminar_programa`.

> **Bug**: el loop `while(1)` en main.c (línea 71) **nunca termina**. Las líneas de cleanup (106-110) son inalcanzables. Memory leak garantizado al matar el proceso.

### 1.2 Bucle principal

El MS no tiene un único bucle. Tiene **1 hilo principal** (server de CPUs en loop) + **N hilos `atender_cliente_cpu`** (uno por CPU) + **1 hilo `atender_kernel_memory`** (uno para KM).

```
main
├── crear_conexion(KM) → handshake_cliente → send(tamano)
├── pthread_detach(atender_kernel_memory)
│
├── crear_servidor(PUERTO)
│   while (1):
│     socket_cpu = accept()
│     handshake_server(socket_cpu)
│     recv(id_cpu)
│     if (id_cpu != -1):
│       pthread_detach(atender_cliente_cpu(args))
│       free(socket_cpu)  // ⚠️ double-free? ver bug
│
├── atender_kernel_memory (1 hilo, detached)
│   while (1):
│     cod_op = recibir_operacion(socket_km)
│     if (cod_op == -1): break (KM desconectado)
│     recv(payload_size)
│     switch (cod_op):
│       OPCODE_KM_MS_READ → MS read
│       OPCODE_KM_MS_WRITE → MS write
│   close(socket_km), free(args)
│
└── atender_cliente_cpu (1 por CPU, detached)
    while (1):
      cod_op = recibir_operacion(socket_cpu)
      if (cod_op == -1): break (CPU desconectada)
      recv(payload_size)
      switch (cod_op):
        OPCODE_MS_READ → MS read
        OPCODE_MS_WRITE → MS write
    close(socket_cpu), free(args)
```

### 1.3 Representación de memoria

```c
void* memoria_principal;  // malloc(tamano_memoria)
```

**Modelo de memoria**: buffer lineal contiguo de `tamano_memoria` bytes. Indexado por **dirección física** (offset desde 0).

**Sin segmentación**: las direcciones que recibe MS son **físicas** directamente. El MS no sabe nada de segmentación ni tablas — eso es responsabilidad de KM y CPU.

**Sin swap**: todo el contenido vive en RAM. No hay persistencia a disco.

### 1.4 Estructura `t_config_memory_stick`

```c
typedef struct {
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* puerto_escucha;       // Puerto donde escuchan CPUs
    int   memory_delay;         // ms de delay artificial para simular latencia
    char* log_level;
} t_config_memory_stick;
```

### 1.5 Opcodes implementados

El MS implementa su propio protocolo **híbrido** (ver [sección 2](#2-interacción-con-otros-módulos)):

| Opcode | Valor | Dirección | Significado |
|---|---|---|---|
| `OPCODE_ACK` | `0x00FF` | MS → cliente | Confirmación genérica |
| `OPCODE_MS_READ` | `0x0401` | CPU → MS | Leer bytes |
| `OPCODE_MS_READ_RSP` | `0x0402` | MS → CPU | Respuesta de lectura |
| `OPCODE_MS_WRITE` | `0x0403` | CPU → MS | Escribir bytes |
| `OPCODE_KM_MS_READ` | `0x0501` | KM → MS | Leer bytes (vía KM) |
| `OPCODE_KM_MS_READ_RSP` | `0x0502` | MS → KM | Respuesta de lectura |
| `OPCODE_KM_MS_WRITE` | `0x0503` | KM → MS | Escribir bytes (vía KM) |

> **Nota**: Los opcodes `OPCODE_MS_*` **coinciden** con los definidos en `cpu/src/comunicacion.h`, pero el **formato del mensaje es distinto** (ver [sección 2.3](#23-ms-↔-cpu-formato-de-mensaje)). Es por coincidencia numérica; la CPU real envía con header de 8 bytes, no con el formato custom del MS.

### 1.6 Estructura de los argumentos de hilos

```c
typedef struct {
    int socket_cliente;
    int id_cpu;
    t_log* logger;
    void* memoria_principal;       // puntero a malloc()
    t_config_memory_stick* config;
    int tamano_memoria;
    pthread_mutex_t* mutex_memoria; // protección del buffer
} t_hilo_cpu_args;

typedef struct {
    int socket_kernel_memory;
    t_log* logger;
    void* memoria_principal;
    t_config_memory_stick* config;
    int tamano_memoria;
    pthread_mutex_t* mutex_memoria;
} t_hilo_kernel_memory_args;
```

---

## 2. Interacción con los otros módulos

### 2.1 Diagrama de conexiones

```
   [ Kernel Memory ]◄──── socket_km (1, cliente)
                                ▲
                                │ PROTOCOLO HÍBRIDO custom
                                │ (ver 2.2)
                                │
                          [ Memory Stick ]
                          (server multi-cliente
                           + cliente de KM)
                                ▲
                                │ PROTOCOLO HÍBRIDO custom
                                │ (ver 2.3)
   [ CPUS (N) ]◄────────────┘
   (1 por hilo detached)
```

### 2.2 MS ↔ Kernel Memory (formato custom)

**Handshake** (legacy `socket.c`):
1. MS → KM: `int32_t magic = 99` (1 send).
2. KM → MS: `int32_t result` (1 send).
3. MS → KM: `int32_t tamano_memory_stick` (1 send). Informa el tamaño del MS a KM.

**Formato de mensajes** (DESPUÉS del handshake):

```
[opcode uint32_t] [payload_size uint32_t] [datos...]
```

Este formato **NO es el protocolo nuevo** (header de 8 bytes packed en una struct). Es un protocolo custom que envía 3 elementos por separado.

**Opcodes KM → MS**:

| Opcode | Payload entrada | Respuesta |
|---|---|---|
| `OPCODE_KM_MS_READ` | `[dir_fisica u32] [tamanio u32]` | `OPCODE_KM_MS_READ_RSP` + `[tamanio_leido u32]` + `[datos...]` (si OK) o `OPCODE_KM_MS_READ_RSP` + `[tamanio_leido=0]` (si error) |
| `OPCODE_KM_MS_WRITE` | `[dir_fisica u32] [tamanio u32] [datos...]` | `OPCODE_ACK` + `[payload_size=0]` |

### 2.3 MS ↔ CPU (formato custom)

**Handshake** (legacy `socket.c`):
1. CPU → MS: `int32_t magic = 99` (1 send).
2. MS → CPU: `int32_t result` (1 send).
3. CPU → MS: `int32_t id_cpu` (1 send). Identificador de la CPU.

**Formato de mensajes** (DESPUÉS del handshake): **idéntico** al de KM:
```
[opcode uint32_t] [payload_size uint32_t] [datos...]
```

**Opcodes CPU → MS**:

| Opcode | Payload entrada | Respuesta |
|---|---|---|
| `OPCODE_MS_READ` | `[dir_fisica u32] [tamanio u32]` | `OPCODE_MS_READ_RSP` + `[tamanio_leido u32]` + `[datos...]` (si OK) o `OPCODE_MS_READ_RSP` + `[tamanio_leido=0]` (si error) |
| `OPCODE_MS_WRITE` | `[dir_fisica u32] [tamanio u32] [datos...]` | `OPCODE_ACK` + `[payload_size=0]` |

> **Importante**: aunque los **números de opcode** (`0x0401`, `0x0402`, `0x0403`, `0x00FF`) coinciden con los definidos en `cpu/src/comunicacion.h`, el **formato del mensaje** NO coincide. La CPU real envía con header packed de 8 bytes; el MS espera 3 elementos por separado. **No se van a entender** en la práctica.

### 2.4 Flujo de lectura (MS_READ)

```
1. CPU → MS: OPCODE_MS_READ + [dir_fisica u32] + [tamanio u32]
2. MS recibe opcode y payload_size
3. MS recibe dir_fisica y tamanio
4. MS: log "Peticion de lectura - Dir. Fisica: X - Tamano: Y"
5. MS: usleep(memory_delay * 1000)  # simula latencia
6. Validación: si dir_fisica + tamanio > tamano_memoria → error
7. MS: malloc(tamanio); memcpy(mem + dir_fisica, buffer, tamanio)
8. MS → CPU: OPCODE_MS_READ_RSP + [tamanio u32] + [datos...]
9. MS: log "## Lectura de N bytes"
10. free(buffer temporal)
```

### 2.5 Flujo de escritura (MS_WRITE)

```
1. CPU → MS: OPCODE_MS_WRITE + [dir_fisica u32] + [tamanio u32] + [datos u8 * tamanio]
2. MS recibe opcode y payload_size (payload_size debe ser 8 + tamanio)
3. MS recibe dir_fisica y tamanio
4. Validación: si payload_size != 8 + tamanio → error
5. MS: malloc(tamanio); recv(datos, tamanio)
6. MS: log "Peticion de escritura - Dir. Fisica: X - Tamano: Y"
7. MS: usleep(memory_delay * 1000)
8. Validación: si dir_fisica + tamanio > tamano_memoria → error
9. MS: memcpy(mem + dir_fisica, buffer, tamanio)
10. MS → CPU: OPCODE_ACK + [payload_size=0]
11. MS: log "## Escritura de N bytes"
12. free(buffer temporal)
```

### 2.6 Validación de bounds

Ambos flujos validan que la dirección física + tamaño no excedan `tamano_memoria`. Si exceden, devuelven error (lectura: `tamanio=0`; escritura: `OPCODE_ACK` con payload_size=0 pero sin escribir nada).

```c
if (direccion_fisica > (uint32_t)tamano_memoria - tamanio) {
    // error: fuera de rango
}
```

> **Bug menor**: si `tamano_memoria < tamanio` (overflow), `tamano_memoria - tamanio` hace underflow a un valor enorme. La comparación falla de forma inesperada. Debería validarse `tamanio > tamano_memoria` primero.

---

## 3. Lo que falta implementar

### 3.1 Funcionalidad core

| Item | Descripción | Prioridad |
|---|---|---|
| **Migrar al protocolo nuevo** | Hoy el MS usa su propio protocolo custom (no legacy, no nuevo). CPU y KS usan el protocolo nuevo con header de 8 bytes. **No se van a entender.** | **BLOQUEANTE** |
| **Handshake con CPU usando protocolo nuevo** | Hoy `handshake_server(...)` (magic 99). Migrar a `handshake_servidor(...)` con header. | **BLOQUEANTE** |
| **Handshake con KM usando protocolo nuevo** | Hoy `handshake_cliente(...)` (magic 99). Migrar a `handshake_client(...)` con header. | **BLOQUEANTE** |
| **Reemplazar `recibir_operacion` con `recibir_mensaje`** | Hoy se usa la función legacy `recibir_operacion` (recv suelta de int32). Migrar al protocolo nuevo con header de 8 bytes. | **BLOQUEANTE** |
| **Reemplazar `send()` sueltos con `enviar_mensaje`** | Hoy se hace `send(socket, &op, 4, 0)` + `send(socket, &size, 4, 0)` + `send(socket, datos, N, 0)`. Migrar a un único `enviar_mensaje(socket, opcode, payload, size)`. | **BLOQUEANTE** |
| **Reemplazar `recv()` sueltos con `recibir_mensaje`** | Similar al anterior. | **BLOQUEANTE** |
| **Loop en `atender_hilo_*`** | El MS no tiene `atender_hilo_kernel_memory` con while(1); el actual `atender_hilo_swap` del KM sí lo tiene. Hoy MS acepta una conexión y sale. | MEDIA |
| **Cleanup en `main.c`** | El loop `while(1)` nunca termina. Las líneas de cleanup (106-110) son inalcanzables. Hoy si se mata el proceso, hay memory leak. | BAJA |
| **Soporte para múltiples MS simultáneos** | Hoy cada proceso MS maneja 1 buffer. Está OK para el spec, pero verificar. | BAJA |
| **Reporte de NEW_MS_INFO al KM** | Cuando un MS arranca, debe notificar a KM su existencia. Hoy se hace con `send(tamano)` después del handshake, pero falta el opcode formal `OPCODE_NEW_MS_AVAILABLE` o `OPCODE_NEW_MS_INFO`. | MEDIA |
| **Reporte de COMPACT_REQUIRED al KM** | Cuando KM necesita compactar, MS debe cooperar. Hoy no se implementa. | BAJA |

### 3.2 Robustez y mejoras

| Item | Descripción | Prioridad |
|---|---|---|
| **Validación de logger NULL** | Hoy `iniciar_logger` no se valida. Si retorna NULL, el código sigue con logger NULL. | BAJA |
| **Validación de config NULL** | `iniciar_config` retorna NULL si no existe el archivo. Hoy no se valida. | BAJA |
| **Validación de retorno de `crear_conexion`** | Se chequea `-1` con `exit(EXIT_FAILURE)` sin cleanup. | BAJA |
| **Validación de retorno de `crear_servidor`** | Hoy `crear_servidor` aborta en error (no retorna). El código asume que retorna socket válido. | BAJA |
| **Manejo de EINTR** | `recv` y `accept` no reintentan en EINTR. | BAJA |
| **Manejo de señales (SIGINT, SIGTERM)** | No hay handler. Ctrl+C mata sin cleanup. La memoria queda allocada. | MEDIA |
| **Bug: loop `while(1)` en main.c nunca termina** | El cleanup (líneas 106-110) es inalcanzable. Memory leak garantizado. | MEDIA |
| **Bug: validación de bounds con underflow** | Si `tamanio > tamano_memoria`, `tamano_memoria - tamanio` underflow. | ALTA |
| **Bug: `validar_recurso` aborta en lugar de retornar error** | `validar_recurso(buffer, "X", "malloc")` llama `abort()` si es NULL. Debería retornar error. | BAJA |
| **Race en `atender_operaciones_memoria`** | Usa `args` pasados por stack al hilo detached. Si main retorna antes de que el hilo use los args, hay race. Hoy el loop de main es infinito, así que en la práctica no hay race, pero es frágil. | BAJA |
| **Validar payload_size antes de recv** | Hoy se recibe `payload_size` pero no se valida que sea consistente con el opcode antes de recv los siguientes campos. | BAJA |

### 3.3 Integración con otros módulos

| Item | Descripción | Prioridad |
|---|---|---|
| **Migrar MS al protocolo nuevo** | MS usa protocolo custom (opcodes `0x0401`/`0x0501` con formato custom). CPU/KS usan protocolo nuevo (header de 8 bytes, `OPCODE_FETCH_INSTRUCTION=0x0301`). **No se van a entender.** | **BLOQUEANTE** |
| **Coordinación de MS discovery** | Hoy el MS se anuncia a KM con `send(tamano)`. Falta el opcode formal `OPCODE_NEW_MS_AVAILABLE` que KM propague a las CPUs. | MEDIA |
| **Coordinación con KM durante compactación** | Hoy MS no implementa `OPCODE_COMPACT_REQUIRED` ni `OPCODE_COMPACT_ACK`. | BAJA |
| ✅ **CPU ya usa protocolo nuevo** | CPU envía `OPCODE_MS_READ`/`OPCODE_MS_WRITE` con header de 8 bytes. El MS no las entiende porque usa formato custom con números coincidentes. | — |
| ✅ **KS ya migrado** | KS ya usa protocolo nuevo. | — |
| ⏳ **KM pendiente** | KM aún usa protocolo legacy. | **BLOQUEANTE** |

### 3.4 Testing y logging

| Item | Descripción | Prioridad |
|---|---|---|
| **Tests de read/write** | No hay tests automatizados. | BAJA |
| **Tests de bounds** | No hay tests para accesos fuera de rango. | BAJA |
| **Logs obligatorios del spec** | `"## PID: X - Acción: LEER/ESCRIBIR - Dirección Física: N - Valor: V"`. Hoy el MS loguea `"Peticion de lectura - Dir. Fisica: X - Tamano: Y"` y `"## Lectura de N bytes"`. Falta el PID y el valor. | BAJA |
| **Log de desconexión de CPU** | Hoy solo se loguea al detectar recv == -1 (`La CPU #X se ha desconectado`). No hay log al desconectarse por `close()`. | BAJA |

---

## 4. Resumen ejecutivo

| Categoría | Items | Estado |
|---|---|---|
| Funcionalidad core del MS | 11 | Básico funcional (read/write con memoria contigua), 1 BLOQUEANTE (migración protocolo) |
| Robustez | 11 | 0 implementados, 2 bugs conocidos (loop infinito en main, underflow en bounds) |
| Integración con otros módulos | 6 | **2 BLOQUEANTES** (MS, KM) — CPU/KS ya migrados |
| Testing/logs | 4 | Logging parcial, sin tests |

**El MS está en un estado intermedio.** El flujo básico de read/write funciona, pero el protocolo no se entiende con CPU/KS/KM reales. La migración al protocolo nuevo es **BLOQUEANTE** para integración end-to-end.

---

## 6. Robustez implementada

**Ninguna robustez implementada todavía.** El código es funcional pero sin validaciones. Ver [sección 3.2](#32-robustez-y-mejoras) para la lista completa de pendientes.

---

## 5. Archivos del módulo

```
memory_stick/
├── Makefile
├── settings.mk
├── memory_stick.config
├── bin/                      # Binario compilado
├── obj/                      # Objetos intermedios
└── src/
    ├── main.c                # Inicialización, server de CPUs, conexión a KM
    ├── utils.c                # cargar_configuracion, atender_operaciones_memoria, atender_*_cliente
    └── utils.h                # t_config_memory_stick, t_hilo_cpu_args, t_hilo_kernel_memory_args, opcodes
```

**Notas arquitectónicas**:
- Usa `<utils/socket.h>` legacy (no `<utils/comunicacion_utils.h>`). El protocolo es **custom**, distinto del legacy y del nuevo.
- **Multi-threaded**: cada cliente atendido (CPU, KM) corre en su propio hilo con `pthread_detach`. La memoria se protege con `pthread_mutex_t`.
- El mutex `mutex_memoria` se lockea brevemente en cada read/write para minimizar contención.
- Los **opcodes numéricos** (`0x0401`/`0x0402`/`0x0403`) coinciden con los de CPU por coincidencia; el formato de mensaje es completamente distinto.
- Hay un **bug de loop infinito** en main.c:71: el `while(1)` con `accept()` nunca termina, haciendo que el cleanup (líneas 106-110) sea inalcanzable. Memory leak garantizado al matar el proceso.
- `validar_recurso()` (de `utils/herramientas.h`) hace `abort()` si el puntero es NULL, en vez de retornar. Aceptable para errores fatales pero abrupto.
- **No hay tests automatizados** ni suite de integración.
- Las opcodes `OPCODE_MS_*` están definidas en `utils.h:10-12`. Las `OPCODE_KM_MS_*` en líneas 13-15.
