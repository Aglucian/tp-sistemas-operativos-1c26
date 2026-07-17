# Módulo I/O — Funcionamiento y Estado

> Documentación técnica del módulo I/O. Describe la implementación actual, su interacción con los demás módulos y lo que falta para completarlo.

---

## 1. Funcionamiento interno

### 1.1 Inicialización (`main.c`)

> ⚠️ **Estado**: el módulo I/O está en estado **embrionario**. El `main.c` actual es un placeholder de ~44 líneas con un bug pre-existente y código comentado. Casi todo lo descrito a continuación es lo que **debería** hacer, no lo que hace hoy.

1. **Bug pre-existente (línea 25)**: `archivo_Config` no está declarado. La variable declarada es `aConfig` (línea 4). Esto **no compila**:
   ```c
   archivo_Config = config_create("IO.config");  // ERROR: archivo_Config undeclared
   ```

2. **El código está literalmente lleno de TODOs** (líneas 10-16):
   ```c
   // validar argc
   // leer config
   // parsear tipo
   // crear logger
   // conectarse al kernel scheduler
   // handshake
   // loop de atencion
   ```

3. **Creación del logger** (`tp_requiemSO.log` con módulo `log_IO`):
   - Si retorna NULL, `return -1` (no `EXIT_FAILURE`).
   - Loguea "Se ha creado el log exitosamente".

4. **Bug**: el path del config es **hardcodeado** a `"IO.config"`. No se aceptan argumentos de línea de comandos. Hay dos archivos de config en el proyecto:
   - `io/io.config` (con `IP=192.168.1.X` — no es localhost)
   - `io/src/IO.config` (con `IP=127.0.0.1` — localhost)
   
   Es ambiguo cuál se usa. El `config_create("IO.config")` busca relativo al CWD.

5. **Bug**: `config_get_string_value(aConfig, ...)` se llama en línea 32, pero `aConfig` puede ser NULL (no se valida después de `config_create`).

6. **Inicializar puerto** (server para KS):
   - `inicializarPuerto(PUERTO_KERNEL_SCHEDULER)`.
   - Si retorna != 0, loguea "El servidor esta escuchando kernel scheduler".
   - `inicializarPuerto` es legacy: usa `crear_servidor` que puede abortar.

7. **Aceptar conexión**:
   - `escucharPuerto(kernel_scheduler_fd)` (acepta UNA conexión).
   - Si retorna != 0, loguea "El servidor se conecto con kernel scheduler".

8. **Return 0**. No hay loop de servicio, no hay manejo de peticiones.

> En la práctica, el I/O actual solo:
> - Crea logger.
> - Intenta abrir config (con bug de variable no declarada).
> - Inicializa un puerto server.
> - Acepta UNA conexión.
> - Retorna 0.
> 
> No implementa ningún servicio.

### 1.2 Bucle principal

**No existe**. El programa retorna 0 después de aceptar una conexión. No hay hilo de atención, no hay loop de servicio, no hay manejo de peticiones.

### 1.3 Tipos de I/O soportados

El spec define 3 tipos de operaciones I/O:
- **STDOUT**: imprimir a stdout (consola).
- **STDIN**: leer de stdin (teclado).
- **SLEEP**: dormir N milisegundos.

> **Ninguno implementado.**

### 1.4 Estructura `t_config_cpu` (mal nombrada)

```c
typedef struct {
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* log_level;
} t_config_cpu;
```

> **Bug**: la struct se llama `t_config_cpu` pero es del módulo I/O. El campo `ip_kernel_memory` debería ser `ip_kernel_scheduler` (el I/O habla con KS, no con KM). **No se usa la struct** en `main.c` (las variables son globales `aConfig` y `logger`).

### 1.5 Configuración

```
LOG_LEVEL=INFO
IP=192.168.1.X          # o 127.0.0.1 según el archivo
PUERTO_KERNEL_SCHEDULER=8000   # o 8004
```

> Hay **dos archivos de config** en el módulo (`io.config` y `src/IO.config`) con valores distintos. Es un bug de organización.

---

## 2. Interacción con los otros módulos

### 2.1 Diagrama de conexiones

```
   [ Kernel Scheduler ]◄──── socket_ks (1, server)
                                ▲
                                │ PROTOCOLO LEGACY (magic 99)
                                │
                          [ I/O ]
                          (estado actual: solo acepta
                           una conexión y retorna)
```

### 2.2 I/O ↔ Kernel Scheduler (legacy)

**Handshake** (legacy `socket.c`):
1. I/O → KS: `int32_t magic = 99` (1 send).
2. KS → I/O: `int32_t result` (1 send).
3. I/O: retorna 0. **No hay más comunicación.**

**Hoy**: el I/O acepta la conexión pero no procesa ningún opcode.

**Esperado** (cuando se implemente):

| Dirección | Opcode | Payload | Acción |
|---|---|---|---|
| KS → I/O | `OPCODE_IO_REQUEST` | `t_io_request{pid, tipo, [parametros]}` | Procesar I/O según `tipo` |
| I/O → KS | `OPCODE_IO_FINISH` | `t_io_finish{pid, exito}` | Notificar fin |

> El spec del TP define que el I/O recibe un `t_io_identificacion{tipo}` con `"STDIN"`, `"STDOUT"` o `"SLEEP"`, y opera según eso. Hoy KS no manda estos opcodes.

### 2.3 Flujo esperado de STDOUT (no implementado)

```
1. CPU ejecuta STDOUT AX BX
2. CPU → KS: OPCODE_SYSCALL_STDOUT(pid, dir_logica, tam)
3. KS marca el proceso como BLOCKED
4. KS → I/O: OPCODE_IO_REQUEST{tipo="STDOUT", pid, dir_logica, tam}
5. I/O lee `tam` bytes de la memoria (vía KM o directo)
6. I/O imprime a stdout
7. I/O → KS: OPCODE_IO_FINISH{pid, exito=1}
8. KS marca el proceso como READY
9. KS asigna CPU y manda EXECUTE_PROCESS
```

### 2.4 Flujo esperado de STDIN (no implementado)

```
1. CPU ejecuta STDIN AX BX
2. CPU → KS: OPCODE_SYSCALL_STDIN(pid, dir_logica, tam)
3. KS marca el proceso como BLOCKED
4. KS → I/O: OPCODE_IO_REQUEST{tipo="STDIN", pid, dir_logica, tam}
5. I/O lee `tam` bytes de stdin
6. I/O escribe a la memoria (vía KM o directo)
7. I/O → KS: OPCODE_IO_FINISH{pid, exito=1}
8. KS marca el proceso como READY
```

### 2.5 Flujo esperado de SLEEP (no implementado)

```
1. CPU ejecuta SLEEP X
2. CPU → KS: OPCODE_SYSCALL_SLEEP(pid, tiempo_ms)
3. KS marca el proceso como BLOCKED
4. KS → I/O: OPCODE_IO_REQUEST{tipo="SLEEP", pid, tiempo_ms}
5. I/O duerme `tiempo_ms` milisegundos (usleep/select)
6. I/O → KS: OPCODE_IO_FINISH{pid, exito=1}
7. KS marca el proceso como READY
```

---

## 3. Lo que falta implementar

### 3.1 Funcionalidad core

| Item | Descripción | Prioridad |
|---|---|---|
| **Bug: variable `archivo_Config` no declarada** | `main.c:25` usa `archivo_Config` pero solo está `aConfig`. Renombrar. | **BLOQUEANTE** (no compila) |
| **Bug: no parsea argumentos** | `main.c` ignora `argc/argv`. Debería aceptar `[archivo_config] [tipo_io]`. | MEDIA |
| **Bug: 2 archivos de config** | `io.config` (con IP 192.168.1.X) y `io/src/IO.config` (con 127.0.0.1). Consolidar. | BAJA |
| **Bug: `t_config_cpu` mal nombrada** | Struct de I/O usa nombre de CPU. Renombrar a `t_config_io`. | BAJA |
| **Bug: campo `ip_kernel_memory` incorrecto** | I/O habla con KS, no con KM. Renombrar a `ip_kernel_scheduler`. | BAJA |
| **Loop de servicio** | Después de aceptar la conexión, entrar en `while(1)` que recibe opcodes. | **BLOQUEANTE** |
| **Migrar al protocolo nuevo** | I/O usa legacy (magic 99). KS usa protocolo nuevo. **No se van a entender.** | **BLOQUEANTE** |
| **Handshake con KS** | Hoy `inicializarPuerto` + `escucharPuerto` (legacy). Migrar a `crear_servidor` + `handshake_servidor` con header. | **BLOQUEANTE** |
| **`OPCODE_IO_REQUEST`** | Handler que dispatcha según `tipo`: STDOUT, STDIN, SLEEP. | **BLOQUEANTE** |
| **Implementar STDOUT** | Leer `tam` bytes de memoria (vía KM o MS) e imprimir a `printf`. | **BLOQUEANTE** |
| **Implementar STDIN** | Leer `tam` bytes de `fgets` y escribir a memoria. | **BLOQUEANTE** |
| **Implementar SLEEP** | `usleep(tiempo_ms * 1000)`. | **BLOQUEANTE** |
| **`OPCODE_IO_FINISH`** | Enviar a KS cuando termina la operación. | **BLOQUEANTE** |
| **Loop multi-cliente** | Hoy `escucharPuerto` se llama una vez. Debería estar en `while(1)` para aceptar múltiples I/O. | MEDIA |
| **Validación de tiempo_ms** | En SLEEP, si el valor es negativo o cero, decidir qué hacer. | BAJA |

### 3.2 Robustez y mejoras

| Item | Descripción | Prioridad |
|---|---|---|
| **Validación de logger NULL** | `log_create` puede retornar NULL. Hoy se chequea parcialmente, pero el `return -1` en vez de `EXIT_FAILURE` deja un código raro al sistema. | BAJA |
| **Validación de config NULL** | `config_create` puede retornar NULL. Hoy NO se chequea, y peor, se usa `archivo_Config` (variable no declarada) en vez de `aConfig`. | **ALTA** |
| **Validación de `inicializarPuerto`** | Si retorna 0 (falla), no se detecta. | BAJA |
| **Validación de `escucharPuerto`** | Si retorna -1, no se loguea. | BAJA |
| **Manejo de EINTR** | `recv` y `accept` no reintentan en EINTR. | BAJA |
| **Manejo de señales (SIGINT, SIGTERM)** | No hay handler. Ctrl+C mata sin cleanup. | MEDIA |
| **`aConfig` no se libera** | `config_destroy(aConfig)` no se llama nunca. Memory leak. | BAJA |
| **`logger` no se libera** | `log_destroy(logger)` no se llama nunca. Memory leak. | BAJA |
| **Validar que `STDIN` esté disponible** | Si el proceso se ejecuta sin terminal (e.g., desde systemd), `fgets` puede bloquear. | BAJA |
| **Timeout en STDIN** | Si el usuario no escribe nada, el proceso queda colgado indefinidamente. | MEDIA |

### 3.3 Integración con otros módulos

| Item | Descripción | Prioridad |
|---|---|---|
| **Migrar I/O al protocolo nuevo** | I/O usa legacy (magic 99). KS usa protocolo nuevo (header de 8 bytes). **No se van a entender.** | **BLOQUEANTE** |
| **Coordinación con KS para mandar IO_REQUEST** | KS no implementa el envío de I/O. Faltan las opcodes en `kernel_scheduler/src/comunicacion.h` y el handler en KS. | **BLOQUEANTE** |
| ✅ **CPU ya usa protocolo nuevo** | CPU manda `OPCODE_SYSCALL_STDOUT`/`STDIN`/`SLEEP` con header. | — |
| ✅ **KS ya migrado** | — | — |
| ⏳ **KM pendiente** | KM aún usa protocolo legacy. | **BLOQUEANTE** |
| ⏳ **MS pendiente** | MS usa protocolo custom. | **BLOQUEANTE** |
| ⏳ **SWAP pendiente** | SWAP está en estado stub. | **BLOQUEANTE** |

### 3.4 Testing y logging

| Item | Descripción | Prioridad |
|---|---|---|
| **Tests de STDOUT/STDIN/SLEEP** | No hay tests automatizados. | BAJA |
| **Mock de stdin/stdout** | Para tests automatizados, redirigir stdin/stdout. | BAJA |
| **Logs obligatorios del spec** | `"## (PID) - Inicia IO - Tipo: X"`, `"## (PID) - Fin IO"`. | BAJA |

---

## 4. Resumen ejecutivo

| Categoría | Items | Estado |
|---|---|---|
| Funcionalidad core del I/O | 14 | **0 implementados** (placeholder, no compila por bug pre-existente) |
| Robustez | 10 | 0 implementados, 1 ALTA (validación config) |
| Integración con otros módulos | 6 | **4 BLOQUEANTES** (I/O, KS, KM, MS, SWAP) |
| Testing/logs | 3 | Sin tests, logging parcial |

**El I/O está en estado de placeholder crítico**: ni siquiera compila por un bug pre-existente. Es el módulo con menor avance del proyecto.

---

## 6. Robustez implementada

**Ninguna robustez implementada todavía.** El código es un placeholder. Ver [sección 3.2](#32-robustez-y-mejoras) para la lista completa de pendientes.

---

## 5. Archivos del módulo

```
io/
├── Makefile
├── settings.mk
├── io.config                  # IP=192.168.1.X, PUERTO=8000
├── src/
│   ├── main.c                 # Placeholder de ~44 líneas (no compila)
│   ├── main.h                 # t_config_cpu (mal nombrada)
│   └── IO.config              # IP=127.0.0.1, PUERTO=8004 (duplicado)
├── bin/                       # Binario compilado
└── obj/                       # Objetos intermedios
```

**Notas arquitectónicas**:
- Usa `<utils/socket.h>` legacy (no `<utils/comunicacion_utils.h>`).
- El módulo está en estado **embrionario**: solo crea logger, intenta leer config (con bug), inicializa puerto, acepta una conexión, y retorna.
- Hay **múltiples bugs pre-existentes** que deben corregirse antes de implementar el servicio real:
  - `archivo_Config` no declarada (no compila).
  - 2 archivos de config duplicados.
  - Struct mal nombrada (`t_config_cpu` debería ser `t_config_io`).
  - Campo `ip_kernel_memory` incorrecto (debería ser `ip_kernel_scheduler`).
  - No se libera config ni logger.
  - `return 0` sin servicio implementado.
- **No hay tests automatizados** ni suite de integración.
- El spec del TP original define 3 tipos de I/O (STDOUT, STDIN, SLEEP) pero el código actual no implementa ninguno.
- La idea de I/O como proceso separado es que puede haber **N instancias de I/O** corriendo simultáneamente (cada uno responsable de un subconjunto de operaciones). El server multi-cliente de KS debería manejar esto.
