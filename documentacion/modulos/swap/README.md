# Módulo SWAP — Funcionamiento y Estado

> Documentación técnica del módulo SWAP. Describe la implementación actual, su interacción con los demás módulos y lo que falta para completarlo.

---

## 1. Funcionamiento interno

### 1.1 Inicialización (`main.c`)

> ⚠️ **Estado**: el módulo SWAP está en estado **embrionario**. El `main.c` actual es un placeholder de ~48 líneas. Casi todo lo descrito a continuación es lo que **debería** hacer, no lo que hace hoy.

1. **Bug**: el path del config está **hardcodeado** a `"cpu.config"` (`main.c:12`). Debería ser `argv[1]`.

2. **Bug**: el nombre del logger está hardcodeado a `"cpu"` (`main.c:11`). Debería ser `"SWAP"` o `argv[2]`.

3. **Creación del logger** (`cpu.log` con módulo `cpu` — debería ser `swap.log` con módulo `SWAP`).

4. **Carga de configuración** desde `"cpu.config"` (debería ser `argv[1]`).
   - Hoy se cargan: `IP_KERNEL_MEMORY`, `PUERTO_KERNEL_MEMORY`, `LOG_LEVEL`, `SWAP_FILE`, `SWAP_FILE_SIZE`, `BLOCK_SIZE`.

5. **Conexión a Kernel Memory** (rol cliente):
   - `iniciar_conexion(IP_KERNEL_MEMORY, PUERTO_KERNEL_MEMORY)`.
   - `handshake_cliente(conexion, logger)` con magic 99 (legacy).
   - **`liberar_conexion(conexion)` y `return 0`** — el módulo **se cierra inmediatamente** después del handshake. No hay loop, no hay manejo de peticiones.

> En la práctica, el SWAP actual solo se conecta a KM y se desconecta. No implementa ningún servicio.

### 1.2 Bucle principal

**No existe**. El programa termina con `return 0` después del handshake. No hay hilo de accept, no hay loop de servicio, no hay manejo de peticiones.

### 1.3 Estructura `t_config_swap`

```c
typedef struct {
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* log_level;
    char* swap_file_path;     // Path al archivo binario de swap
    char* swap_file_size;     // Tamaño total del archivo (en bytes)
    char* block_size;         // Tamaño de bloque (en bytes)
} t_config_swap;
```

> **Bug en `t_config_swap`**: los campos `swap_file_size` y `block_size` son **`char*`** cuando deberían ser **`int`** (o `size_t`). `config_get_string_value` retorna string, y después se intenta usar como número. **No se valida el tamaño ni el bloque en ningún lado.**

### 1.4 Almacenamiento de swap

**Hoy no implementado**. El spec define:
- Archivo binario en `SWAP_FILE_PATH` (típicamente `/tmp/tp_so_swapfile.bin`).
- Tamaño total `SWAP_FILE_SIZE` (ej: 2048 bytes).
- Bloques de `BLOCK_SIZE` bytes (ej: 64 bytes → 32 bloques total).

**Diseño esperado**:
- `open(SWAP_FILE_PATH, O_RDWR | O_CREAT)` para crear/abrir el archivo.
- `ftruncate(fd, SWAP_FILE_SIZE)` para dimensionar.
- `mmap(...)` para tener un puntero directo al archivo.
- Cada bloque tiene un header con `pid + estado (libre/ocupado) + checksum`.
- Los procesos se persisten byte a byte en bloques asignados.

### 1.5 Operaciones esperadas

El SWAP debería implementar las siguientes operaciones (definidas en `kernel_scheduler/src/comunicacion.h`):

| Opcode | Operación |
|---|---|
| `OPCODE_SUSPEND_PROCESS` | Persistir un proceso a disco (liberar memoria, escribir a swap). |
| `OPCODE_UNSUSPEND_PROCESS` | Leer un proceso de disco (reservar memoria, copiar de swap). |
| `OPCODE_UNSUSPEND_RESULT` | Confirmar el resultado de un dessuspend. |

> **Ninguna de estas está implementada en el SWAP actual.**

---

## 2. Interacción con los otros módulos

### 2.1 Diagrama de conexiones

```
   [ Kernel Memory ]◄──── socket_swap (1, cliente)
                                ▲
                                │ PROTOCOLO LEGACY (magic 99)
                                │
                          [ SWAP ]
                          (estado actual: solo handshake,
                           sin servicio real)
```

### 2.2 SWAP ↔ Kernel Memory (legacy)

**Handshake** (legacy `socket.c`):
1. SWAP → KM: `int32_t magic = 99` (1 send).
2. KM → SWAP: `int32_t result` (1 send).
3. SWAP: `liberar_conexion(conexion)` — cierra inmediatamente.

**Hoy**: no hay más comunicación. SWAP no recibe ni envía ningún opcode.

**Esperado** (cuando se implemente):

| Dirección | Opcode | Payload |
|---|---|---|
| KM → SWAP | `OPCODE_SUSPEND_PROCESS` | `t_suspender_proceso{pid}` |
| KM → SWAP | `OPCODE_UNSUSPEND_PROCESS` | `t_dessuspender_proceso{pid}` |
| SWAP → KM | `OPCODE_UNSUSPEND_RESULT` | `t_dessuspender_resultado{pid, exito}` |

> **Hoy**: `kernel_memory/src/comunicacion.c:6-16` implementa el `atender_hilo_swap` que solo acepta la conexión y sale. No procesa opcodes. Y `kernel_scheduler` no tiene opcodes para enviar a SWAP — debe ser KM quien coordine.

### 2.3 Flujo esperado de suspensión (no implementado)

```
1. Proceso en estado BLOCKED excede suspension_timeout
2. KS detecta y manda OPCODE_SUSPEND_PROCESS a KM
3. KM elige un MS con espacio, copia páginas a MS
4. KM manda OPCODE_SUSPEND_PROCESS(pid) a SWAP
5. SWAP asigna un bloque libre en SWAP_FILE
6. SWAP escribe el estado del proceso (PC, registros, segmentos) en el bloque
7. SWAP → KM: ACK
8. KM → KS: ACK
9. KS cambia estado del proceso a SUSPENDED_BLOCKED
```

### 2.4 Flujo esperado de dessuspensión (no implementado)

```
1. Llega momento de ressucitar un proceso
2. KM elige un MS con espacio, lee páginas de SWAP
3. KM manda OPCODE_UNSUSPEND_PROCESS(pid) a SWAP
4. SWAP busca el bloque con ese pid
5. SWAP lee el estado del proceso del bloque
6. SWAP → KM: OPCODE_UNSUSPEND_RESULT(pid, exito=1)
7. KM restaura el contexto en MS
8. KM → KS: ACK
9. KS cambia estado del proceso a SUSPENDED_READY o BLOCKED
```

---

## 3. Lo que falta implementar

### 3.1 Funcionalidad core

| Item | Descripción | Prioridad |
|---|---|---|
| **Bug: path del config hardcodeado** | `main.c:12` usa `"cpu.config"`. Debe usar `argv[1]`. | ALTA |
| **Bug: nombre del logger hardcodeado** | `main.c:11` usa `"cpu"`. Debe usar `argv[2]` o `"SWAP"`. | ALTA |
| **Bug: `t_config_swap` con tipos incorrectos** | `swap_file_size` y `block_size` son `char*` cuando deberían ser `int`. | ALTA |
| **Bug: SWAP se cierra después del handshake** | No hay loop de servicio. Después de `liberar_conexion`, el módulo termina. | **BLOQUEANTE** |
| **Loop de servicio** | Después del handshake, entrar en `while(1)` que recibe opcodes de KM. | **BLOQUEANTE** |
| **Apertura del archivo de swap** | `open(SWAP_FILE_PATH, O_RDWR \| O_CREAT)` + `ftruncate` + `mmap`. | **BLOQUEANTE** |
| **Tabla de bloques** | Llevar registro de bloques libres/ocupados. Algoritmo de asignación (FIRST, BEST, etc.). | **BLOQUEANTE** |
| **`OPCODE_SUSPEND_PROCESS`** | Handler: serializar el estado del proceso, escribir al bloque asignado, retornar ACK. | **BLOQUEANTE** |
| **`OPCODE_UNSUSPEND_PROCESS`** | Handler: buscar bloque con el pid, leer, retornar `OPCODE_UNSUSPEND_RESULT`. | **BLOQUEANTE** |
| **`OPCODE_UNSUSPEND_RESULT`** | Envío a KM con `exito=1` o `exito=0`. | **BLOQUEANTE** |
| **Migrar al protocolo nuevo** | SWAP usa legacy (magic 99). Migrar a `handshake_client` con header de 8 bytes. | **BLOQUEANTE** |
| **Reemplazar `iniciar_conexion`** | Hoy usa la legacy. Migrar a `crear_conexion` + `handshake_client` del nuevo protocolo. | **BLOQUEANTE** |

### 3.2 Robustez y mejoras

| Item | Descripción | Prioridad |
|---|---|---|
| **Validación de logger NULL** | `iniciar_logger` no se valida. | BAJA |
| **Validación de config NULL** | `iniciar_config` retorna NULL si no existe el archivo. Hoy no se valida. | BAJA |
| **Validación de `SWAP_FILE_PATH`** | Si el path no es escribible, abortar. | MEDIA |
| **Validación de `SWAP_FILE_SIZE` y `BLOCK_SIZE`** | Hoy son strings, no se pueden validar. Convertir a `int` en `cargar_configuracion`. | ALTA |
| **Manejo de EINTR** | `recv` no reintenta en EINTR. | BAJA |
| **Manejo de señales (SIGINT, SIGTERM)** | No hay handler. Ctrl+C mata sin `munmap` ni `close(fd)`. La memoria mapeada queda colgada. | MEDIA |
| **Checksum en bloques** | Para detectar corrupción del swap. | BAJA |
| **Recuperación de errores de I/O** | Si `read()`/`write()` falla a mitad, dejar el bloque marcado como inconsistente. | BAJA |
| **Lock de archivo** | Si hay múltiples SWAP (no debería, pero por las dudas), lockear. | BAJA |

### 3.3 Integración con otros módulos

| Item | Descripción | Prioridad |
|---|---|---|
| **Migrar SWAP al protocolo nuevo** | SWAP usa legacy (magic 99). KM usa legacy. CPU/KS usan nuevo. **No se van a entender.** | **BLOQUEANTE** |
| **Coordinación con KM para suspender/dessuspender** | KM no implementa `OPCODE_SUSPEND_PROCESS` ni `OPCODE_UNSUSPEND_PROCESS` (`comunicacion.c:6-16` solo acepta la conexión y sale). | **BLOQUEANTE** |
| ✅ **CPU ya usa protocolo nuevo** | — | — |
| ✅ **KS ya migrado** | — | — |
| ⏳ **KM pendiente** | KM usa protocolo legacy. | **BLOQUEANTE** |
| ⏳ **MS pendiente** | MS usa protocolo custom. | **BLOQUEANTE** |

### 3.4 Testing y logging

| Item | Descripción | Prioridad |
|---|---|---|
| **Tests de asignación de bloques** | No hay tests automatizados. | BAJA |
| **Tests de persistencia** | Verificar que el contenido escrito a swap se puede leer idéntico. | BAJA |
| **Tests de recuperación de errores** | Simular fallos de disco y verificar recovery. | BAJA |
| **Logs obligatorios del spec** | `"## (PID) - Suspendido a swap"`, `"## (PID) - Dessuspendido de swap"`. | BAJA |

---

## 4. Resumen ejecutivo

| Categoría | Items | Estado |
|---|---|---|
| Funcionalidad core del SWAP | 12 | **0 implementados** — solo handshake stub |
| Robustez | 9 | 0 implementados, 2 ALTA (tipos incorrectos, hardcoded paths) |
| Integración con otros módulos | 5 | **3 BLOQUEANTES** (SWAP, KM, MS) — CPU/KS ya migrados |
| Testing/logs | 4 | Sin tests, logging parcial |

**El SWAP está en estado de placeholder.** El módulo se conecta a KM, hace handshake, y se cierra. No implementa ninguna operación real. Es el módulo con mayor deuda técnica del proyecto.

---

## 6. Robustez implementada

**Ninguna robustez implementada todavía.** Ver [sección 3.2](#32-robustez-y-mejoras) para la lista de pendientes.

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
    ├── main.c                # Placeholder de ~48 líneas
    └── main.h                # t_config_swap (con tipos incorrectos)
```

**Notas arquitectónicas**:
- Usa `<utils/socket.h>` legacy (no `<utils/comunicacion_utils.h>`). El handshake es magic 99.
- El módulo está en estado **embrionario**: solo handshake y exit.
- Hay **múltiples bugs estructurales** que deben corregirse antes de implementar el servicio real:
  - Path del config hardcodeado.
  - Logger name hardcodeado.
  - `swap_file_size` y `block_size` son `char*` (deberían ser `int`).
  - El programa termina inmediatamente después del handshake.
- **No hay tests automatizados** ni suite de integración.
- El archivo de swap (`SWAP_FILE_PATH`) **no se crea ni se abre** en el código actual. Cuando se implemente, hay que decidir entre `fopen` + `fread/fwrite` o `open` + `mmap` (más eficiente para accesos aleatorios).
- El spec original define el SWAP como persistencia a disco de procesos suspendidos. El diseño real se hará cuando se implemente el handler `OPCODE_SUSPEND_PROCESS`.
