# Módulo SWAP — Funcionamiento y Estado

> Documentación técnica del módulo SWAP. Describe la implementación actual, su interacción con los demás módulos y lo que falta para completarlo.

> **Última actualización**: 2026-07-17 — servicio completo implementado.

---

## 1. Funcionamiento interno

### 1.1 Inicialización (`main.c`)

1. **Parseo de argumentos de línea de comandos**: `[archivo_config]`. Aborta con `EXIT_FAILURE` si falta.

2. **Creación del logger** (`swap.log` con módulo `SWAP`). Si retorna NULL, aborta.

3. **Registro de signal handlers** para `SIGINT` y `SIGTERM` (cleanup con `munmap` + `close`).

4. **Carga de configuración** desde `argv[1]`. Si retorna NULL, aborta.

5. **Inicialización de SWAP** con `swap_inicializar`:
   - `open(SWAP_FILE_PATH, O_RDWR | O_CREAT, 0600)`.
   - `ftruncate(fd, SWAP_FILE_SIZE)` solo si el tamaño no coincide.
   - `mmap(NULL, SWAP_FILE_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)`.
   - Valida `block_size > sizeof(t_bloque_header)` (evita underflow).
   - Valida `SWAP_FILE_SIZE % BLOCK_SIZE == 0` (evita división no entera).
   - Crea tabla de bloques en memoria con `cantidad_bloques = SWAP_FILE_SIZE / BLOCK_SIZE`.

6. **Conexión a Kernel Memory** (rol cliente):
   - `crear_conexion(IP_KERNEL_MEMORY, PUERTO_KERNEL_MEMORY)` (protocolo nuevo).
   - `handshake_client(socket, OP_HANDSHAKE_SWAP, NULL, 0, logger)` con `OP_ACK` como respuesta.
   - Si falla, aborta.

7. **Loop de servicio** con `swap_loop_servicio`:
   - Recibe opcodes con `recibir_mensaje`.
   - Dispatcha según el opcode: `OP_SWAP_SUSPEND`, `OP_SWAP_UNSUSPEND`, `OP_SWAP_FREE`.

8. **Cleanup** post-loop: `cerrar_conexion`, `swap_destruir` (munmap + close), `config_destroy`, `log_destroy`.

### 1.2 Loop principal

```
main
├── parse argv[1] (ruta config)
├── crear logger
├── registrar SIGINT/SIGTERM
├── leer config
├── swap_inicializar
│   ├── open archivo
│   ├── ftruncate a SWAP_FILE_SIZE
│   ├── mmap el archivo
│   └── crear tabla de bloques
├── crear_conexion a KM
├── handshake_client con OP_HANDSHAKE_SWAP
├── swap_loop_servicio
│   ├── while (1):
│   │   ├── recibir_mensaje
│   │   ├── switch (opcode):
│   │   │   ├── OP_SWAP_SUSPEND → swap_atender_suspend
│   │   │   ├── OP_SWAP_UNSUSPEND → swap_atender_unsuspend
│   │   │   ├── OP_SWAP_FREE → swap_atender_free
│   │   │   └── default → log warning
│   │   └── free(payload)
│   └── (al desconectar KM, sale del loop)
├── cerrar_conexion
├── swap_destruir (munmap + close)
└── log_destroy
```

### 1.3 Almacenamiento de SWAP

**Archivo binario en disco** mapeado a memoria (`mmap`):

```
Archivo: SWAP_FILE_PATH (ej: /tmp/tp_so_swapfile.bin)
Tamaño:  SWAP_FILE_SIZE bytes (ej: 2048)
Bloques: SWAP_FILE_SIZE / BLOCK_SIZE (ej: 32 bloques de 64 bytes)

Cada bloque:
  [pid (4 bytes)] [tamanio (4 bytes)] [datos (56 bytes)]
                    ▲ header en memoria
                    datos en mmap
```

**Header de bloque** (en memoria, NO en disco):
- `pid` (uint32_t): 0 = libre, otro = ocupado.
- `tamanio` (uint32_t): bytes ocupados de datos.

**Datos** (en mmap): hasta `BLOCK_SIZE - 8` bytes. Si un proceso necesita más, usa N bloques consecutivos con el mismo `pid`.

### 1.4 Estructura `t_config_swap`

```c
typedef struct {
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    int   swap_file_size;     // Tamaño total del archivo (bytes)
    int   block_size;         // Tamaño de bloque (bytes)
    char* log_level;
    char* swap_file_path;
} t_config_swap;
```

### 1.5 Estructura `t_swap_state`

```c
typedef struct {
    int        fd;
    void*      map;              // mmap
    size_t     tamanio_total;
    size_t     block_size;
    size_t     cantidad_bloques;
    t_bloque_header* bloques;   // tabla en memoria
} t_swap_state;
```

### 1.6 Algoritmo de asignación: **First-Fit**

```
swap_asignar_bloque(st, pid, tamanio, datos):
  bytes_restantes = tamanio
  datos_offset = 0
  indices_asignados = []

  for i in 0..cantidad_bloques while bytes_restantes > 0:
    if bloques[i].pid != 0: continue  // bloque ocupado

    chunk = min(bytes_restantes, block_size - 8)
    memcpy(mmap + i*block_size + 8, datos + datos_offset, chunk)
    bloques[i] = { pid, chunk }
    indices_asignados.add(i)
    datos_offset += chunk
    bytes_restantes -= chunk

  if bytes_restantes > 0:
    // ROLLBACK: liberar todos los índices asignados
    for j in indices_asignados:
      bloques[j] = { 0, 0 }
    return -1

  return 0
```

### 1.7 Operaciones implementadas

| Función | Descripción |
|---|---|
| `swap_inicializar(cfg)` | Abre archivo, ftruncate, mmap, crea tabla de bloques. |
| `swap_asignar_bloque(st, pid, tamanio, datos)` | First-Fit con rollback. |
| `swap_liberar_pid(st, pid)` | Marca todos los bloques del pid como libres. |
| `swap_leer_pid(st, pid, &datos, &tamanio)` | Lee todos los bloques del pid y concatena. |
| `swap_destruir(st)` | munmap, close, free. |

---

## 2. Interacción con los otros módulos

### 2.1 Diagrama de conexiones

```
   [ Kernel Memory ]◄──── socket_km (1, cliente)
                                ▲
                                │ PROTOCOLO NUEVO (header 8 bytes)
                                │
                          [ SWAP ]
                          (servicio completo)
```

### 2.2 SWAP ↔ Kernel Memory (protocolo nuevo)

**Handshake**:
1. SWAP → KM: `OP_HANDSHAKE_SWAP` (0x0006) + payload vacío.
2. KM → SWAP: `OP_ACK` (0x00FF).
3. Si falla, SWAP aborta.

**Opcodes** (rango 0x06xx):

| Opcode | Valor | Dirección | Payload |
|---|---|---|---|
| `OP_SWAP_SUSPEND` | 0x0601 | KM → SWAP | `t_suspend_request{pid, tamanio, datos[]}` |
| `OP_SWAP_SUSPEND_ACK` | 0x0602 | SWAP → KM | `t_suspend_ack{pid, exito}` |
| `OP_SWAP_UNSUSPEND` | 0x0603 | KM → SWAP | `t_unsuspend_request{pid}` |
| `OP_SWAP_UNSUSPEND_RESULT` | 0x0604 | SWAP → KM | `t_unsuspend_result{pid, exito, tamanio, datos[]}` |
| `OP_SWAP_FREE` | 0x0605 | KM → SWAP | `t_free_request{pid}` |
| `OP_SWAP_FREE_ACK` | 0x0606 | SWAP → KM | `t_free_ack{pid, exito}` |

### 2.3 Flujo de suspensión

```
1. Proceso en estado BLOCKED excede suspension_timeout
2. KS detecta y manda OPCODE_SUSPEND_PROCESS a KM
3. KM elige un MS con espacio, copia páginas a MS
4. KM → SWAP: OPCODE_SUSPEND_PROCESS(pid, tamanio, datos[])
5. SWAP: swap_asignar_bloque(pid, tamanio, datos) — First-Fit
6. SWAP → KM: OPCODE_SUSPEND_ACK(pid, exito=1)
7. KM → KS: ACK
8. KS cambia estado del proceso a SUSPENDED_BLOCKED
```

### 2.4 Flujo de dessuspensión

```
1. Llega momento de ressucitar un proceso
2. KM elige un MS con espacio, lee páginas de SWAP
3. KM → SWAP: OPCODE_UNSUSPEND_PROCESS(pid)
4. SWAP: swap_leer_pid(pid, &datos, &tamanio) — concatena bloques
5. SWAP → KM: OPCODE_UNSUSPEND_RESULT(pid, exito=1, tamanio, datos[])
6. KM restaura el contexto en MS
7. KM → KS: ACK
8. KS cambia estado del proceso a SUSPENDED_READY o BLOCKED
```

### 2.5 Flujo de liberación

```
1. Proceso termina (EXIT) o es compactado
2. KM → SWAP: OPCODE_SWAP_FREE(pid)
3. SWAP: swap_liberar_pid(pid) — marca todos los bloques del pid como libres
4. SWAP → KM: OPCODE_SWAP_FREE_ACK(pid, exito=1)
```

---

## 3. Lo que falta implementar

### 3.1 Funcionalidad core

| Item | Descripción | Estado |
|---|---|---|
| **Servicio de persistencia** | ✅ Implementado: open + ftruncate + mmap + tabla de bloques + First-Fit | — |
| **Loop de servicio** | ✅ Implementado: dispatcha SUSPEND/UNSUSPEND/FREE | — |
| **Algoritmo First-Fit** | ✅ Implementado con rollback si no hay espacio | — |
| **Compactación** | `OPCODE_COMPACT_REQUEST` no implementado. Queda para KM migrado. | BAJA |
| **Checksum en bloques** | Para detectar corrupción del swap | BAJA |

### 3.2 Robustez y mejoras

**Implementado** (ver [sección 6](#6-robustez-implementada)):
- ✅ Validación de logger NULL
- ✅ Validación de config NULL
- ✅ Validación de `block_size > sizeof(t_bloque_header)` (evita underflow)
- ✅ Validación de `SWAP_FILE_SIZE % BLOCK_SIZE == 0` (evita división no entera)
- ✅ Validación de `SWAP_FILE_PATH` (open falla → abort)
- ✅ Manejo de señales (SIGINT, SIGTERM) con cleanup completo
- ✅ Primer-Fit con rollback (libera bloques asignados si no hay espacio)

**Pendiente**:
- **Manejo de EINTR**: `recibir_mensaje` ya reintenta en EINTR (reutiliza la lógica del CPU). No requiere cambios adicionales.
- **Recuperación de errores de I/O**: si `read()`/`write()` falla a mitad, dejar el bloque marcado como inconsistente. **BAJA**.
- **Lock de archivo**: si hay múltiples SWAP (no debería, pero por las dudas), lockear. **BAJA**.
- **Log level del config**: se lee pero no se aplica. **BAJA**.

### 3.3 Integración con otros módulos

| Item | Descripción | Estado |
|---|---|---|
| ✅ **Migrar SWAP al protocolo nuevo** | Implementado. Usa `enviar_mensaje`/`recibir_mensaje` con header de 8 bytes y opcodes `OP_SWAP_*`. | — |
| **Coordinación con KM** | KM debe migrar al protocolo nuevo para poder enviar `OP_SWAP_SUSPEND`/`UNSUSPEND`/`FREE`. Hoy KM solo acepta la conexión con SWAP y sale (`comunicacion.c:6-16`). | **BLOQUEANTE** |
| ✅ **CPU ya usa protocolo nuevo** | — | — |
| ✅ **KS ya migrado** | — | — |
| ⏳ **KM pendiente** | KM aún usa protocolo legacy. | **BLOQUEANTE** |
| ⏳ **MS pendiente** | MS usa protocolo custom. | **BLOQUEANTE** |

### 3.4 Testing y logging

| Item | Descripción | Prioridad |
|---|---|---|
| **Tests de asignación de bloques** | Tests unitarios de First-Fit, rollback, multi-bloque. | BAJA |
| **Tests de persistencia** | Verificar que el contenido escrito a swap se puede leer idéntico. | BAJA |
| **Tests de recuperación de errores** | Simular fallos de disco y verificar recovery. | BAJA |
| **Logs obligatorios del spec** | Ya implementados: `"## (PID) - Proceso suspendido a swap"`, `"## (PID) - Proceso restaurado de swap"`, `"## (PID) - Proceso removido de swap"`. | ✅ |

---

## 4. Resumen ejecutivo

| Categoría | Items | Estado |
|---|---|---|
| Funcionalidad core del SWAP | 5 | 4 implementados, 1 pendiente (compactación) |
| Robustez | 9 | 6 implementados, 3 pendientes (BAJA) |
| Integración con otros módulos | 5 | **2 BLOQUEANTES** (KM, MS) — SWAP ya migrado, CPU/KS OK |
| Testing/logs | 4 | Logs OK, tests pendientes |

**El SWAP está listo para correr en aislamiento.** Falta que KM migre al protocolo nuevo para poder comunicarse.

---

## 6. Robustez implementada

### 6.1 Validaciones de inicialización

- **Logger NULL** (`main.c`): si `iniciar_logger` retorna NULL, aborta con `EXIT_FAILURE`.
- **Config NULL** (`main.c`): si `iniciar_config` retorna NULL, log error y aborta.
- **Validación de `block_size`** (`swap_ops.c:swap_inicializar`): si `block_size <= sizeof(t_bloque_header)` (8 bytes), log error y retorna NULL. Evita underflow de `size_t`.
- **Validación de `SWAP_FILE_SIZE`** (`swap_ops.c:swap_inicializar`): si `SWAP_FILE_SIZE % BLOCK_SIZE != 0`, log error y retorna NULL. Evita división no entera.
- **Validación de `SWAP_FILE_PATH`** (`swap_ops.c:swap_inicializar`): si `open` falla, log error y retorna NULL.

### 6.2 Manejo de errores

- **Rollback en First-Fit** (`swap_ops.c:swap_asignar_bloque`): si no hay espacio suficiente para asignar todos los bloques, libera los ya asignados y retorna -1.
- **Validación de payload demasiado chico** (`swap_protocol.c`): si el payload de un opcode es menor que el struct esperado, log warning y no procesa.
- **Opcode desconocido** (`swap_protocol.c`): log warning y sigue.

### 6.3 Manejo de señales

El SWAP captura `SIGINT` (Ctrl+C) y `SIGTERM`. Al recibir una señal:
- `munmap` del archivo mapeado.
- `close(fd)`.
- `free` de la tabla de bloques.
- `free` de la struct `t_swap_state`.
- `log_destroy`.
- `_exit(EXIT_SUCCESS)`.

### 6.4 Logs obligatorios (cumplidos)

| Log | Mensaje |
|---|---|
| `## (PID) - Proceso suspendido a swap (tamanio=N, bloques=M)` | Después de `swap_asignar_bloque` exitoso |
| `## (PID) - Proceso restaurado de swap (tamanio=N)` | Después de `swap_leer_pid` exitoso |
| `## (PID) - Proceso removido de swap (N bloques liberados)` | Después de `swap_liberar_pid` exitoso |

---

## 5. Archivos del módulo

```
swap/
├── Makefile
├── settings.mk
├── swap.config
├── bin/                      # Binario compilado
├── obj/                      # Objetos intermedios
└── src/
    ├── main.c                # Inicialización, handshake, loop
    ├── main.h                # t_config_swap, t_swap_state, prototipos
    ├── utils.c                # cargar_configuracion
    ├── swap_ops.c             # Lógica de bloques (First-Fit)
    ├── swap_ops.h             # (no creado, prototipos en main.h)
    ├── swap_protocol.c        # Handlers de opcodes
    └── (swap_protocol.h en main.h)
```

**Notas arquitectónicas**:
- Usa `<utils/comunicacion_utils.h>` para el protocolo nuevo (header de 8 bytes, `enviar_mensaje`/`recibir_mensaje`, `handshake_client`).
- **Multi-threaded**: no. Single-threaded. El loop de servicio es secuencial. Si se quiere multi-threaded, agregar `pthread_mutex_t` para la tabla de bloques.
- **Persistencia a archivo** via `mmap` (lectura/escritura eficiente, sin copia intermedia). El archivo se crea con `O_RDWR | O_CREAT` y se dimensiona con `ftruncate` solo si el tamaño no coincide.
- **No hay tests automatizados** ni suite de integración.
- **Algoritmo First-Fit** es simple y suficiente para SWAP. Si se quiere mejor utilización, cambiar a Best-Fit o Buddy-System.
- **Checksum no implementado**: si el archivo se corrompe, SWAP no se entera. Agregar más adelante.
- **Recovery no implementado**: si SWAP se cae durante una escritura, el archivo puede quedar inconsistente. Agregar más adelante.
- **Compactación no implementada**: `OPCODE_COMPACT_REQUEST` queda para cuando KM migre.
- **Estructura de archivos**: `swap_ops.h` y `swap_protocol.h` no se crearon como archivos separados; sus declaraciones están en `main.h`. Esto se puede refactorizar si se quiere más modularidad.
