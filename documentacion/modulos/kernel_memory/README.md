# Módulo Kernel Memory — Funcionamiento y Estado

> Documentación técnica del módulo Kernel Memory. Describe la implementación actual, su interacción con los demás módulos y lo que falta para completarlo.

---

## 1. Funcionamiento interno

### 1.1 Inicialización (`main.c`)

1. **No parsea argumentos de línea de comandos**. El path del config es hardcodeado a `"kernel_memory.config"`.

2. **Creación del logger** (`tp_requiemSO.log` con módulo `log_kernel_memory`).
   - Si retorna NULL, aborta con `EXIT_FAILURE`.

3. **Carga de configuración** vía `iniciar_config("kernel_memory.config")`.
   - Si retorna NULL, destruye el logger y aborta con `EXIT_FAILURE`.

4. **Lanzamiento de 4 hilos**:
   - `atender_hilo_kernel_scheduler` — conexión única con KS en `PUERTO_KERNEL_SCHEDULER`.
   - `atender_hilo_swap` — conexión única con SWAP en `PUERTO_SWAP`.
   - `servidor_memory_stick` — server multi-cliente en `PUERTO_MEMORY_STICK` para N MS.
   - `servidor_cpu` — server multi-cliente en `PUERTO_CPU` para N CPUs.

5. **`pthread_join`** de los 4 hilos (espera bloqueante).

6. **Cleanup final**: `config_destroy(aConfig)` y `log_destroy(logger)`.

### 1.2 Bucle principal

El KM no tiene un único bucle. Tiene **4 hilos persistentes** + **N hilos `atender_cliente_cpu`** (uno por CPU) + **N hilos `atender_cliente_memory_stick`** (uno por MS).

```
main (espera join)
├── atender_hilo_kernel_scheduler (conexión única)
│   socket_server = inicializarPuerto(PUERTO_KERNEL_SCHEDULER)
│   log "Escuchando Kernel Scheduler"
│   socket_ks = escucharPuerto(socket_server)
│   log "Conectado con Kernel Scheduler"
│   // Hoy NO entra en loop — solo acepta una vez y sale
│
├── atender_hilo_swap (conexión única)
│   socket_server = inicializarPuerto(PUERTO_SWAP)
│   log "Escuchando Swap"
│   socket_swap = escucharPuerto(socket_server)
│   log "Conectado con Swap"
│   // Hoy NO entra en loop
│
├── servidor_cpu (server multi-cliente)
│   while (1):
│     socket_cliente = escucharPuerto(PUERTO_CPU)
│     if (socket_cliente == -1) log_error
│     else:
│       log_info "Nueva CPU conectada"
│       crear hilo atender_cliente_cpu (pthread_detach)
│       free(socket_cliente)  // ⚠️ double-free con el hilo (ver bug 3.2)
│
├── servidor_memory_stick (server multi-cliente)
│   while (1):
│     socket_cliente = escucharPuerto(PUERTO_MEMORY_STICK)
│     if (socket_cliente == -1) log_error
│     else:
│       log_info "Nuevo Memory Stick conectado"
│       crear hilo atender_cliente_memory_stick (pthread_detach)
│       free(socket_cliente)  // ⚠️ double-free con el hilo
│
├── atender_cliente_cpu (uno por CPU, detached)
│   cod_op (legacy: int, magic 99 implícito)
│   while (recv(cod_op) > 0):
│     switch (cod_op):
│       OBTENER_INSTRUCCIONES → atender_peticion_cpu
│       LEER_MEMORIA           → atender_peticion_cpu
│       ESCRIBIR_MEMORIA      → atender_peticion_cpu
│       GUARDAR_CONTEXTO       → atender_peticion_cpu
│       OBTENER_CONTEXTO       → atender_peticion_cpu
│
└── atender_cliente_memory_stick (uno por MS, detached)
    while (recv(cod_op) > 0):
      switch (cod_op):
        default → log_warning "Operación desconocida"
    log_info "Memory Stick desconocido"
    close(socket)
```

### 1.3 Mocks de operaciones

Todas las "operaciones de negocio" están **mockeadas** en `operaciones.c`. El módulo NO tiene lógica real de memoria todavía.

| Función | Comportamiento mock |
|---|---|
| `obtener_instruccion_por_pc(pid, pc)` | Si `pc==0` → `"SET AX 10"`, si `pc==1` → `"SUM AX BX"`, si `pc>=2` → `"EXIT"`. Retorna `string_duplicate()` (memoria dinámica). |
| `mock_leer_memoria(pid, dir, tam, &datos)` | `datos = malloc(tam); memset(datos, 'A', tam)`. Retorna `0` (OK). |
| `mock_escribir_memoria(pid, dir, tam)` | Solo log, retorna `0` (OK). |
| `mock_guardar_contexto(pid, regs[4])` | Solo log, retorna `0` (OK). |
| `mock_obtener_contexto(pid, &regs[4])` | Carga regs con `{1, 2, 3, 4}`. |

### 1.4 Estructura `t_config_kernel_memory`

```c
typedef struct {
    char* log_level;               // Nivel de log
    int   segment_max_size;        // Tamaño máximo de segmento (segmentación)
    char* allocation_strategy;     // FIRST, BEST, WORST
    int   instruction_delay;       // ms de delay entre fetch de instrucciones
    int   compaction_delay;        // ms entre compactaciones
    char* scripts_basepath;        // Path base de scripts de instrucciones
    char* ip;
    char* puerto_cpu;
    char* puerto_kernel_scheduler;
    char* puerto_memory_stick;
    char* puerto_swap;
} t_config_kernel_memory;
```

### 1.5 Enum `op_code` (protocolo legacy)

```c
typedef enum {
    PEDIDO_INSTRUCCIONES = 1,
    PEDIDO_ESPACIO_LIBRE = 2,
    PEDIDO_LECTURA       = 3,
    PEDIDO_ESCRITURA     = 4,
} op_code;
```

> **Nota:** Estos son los opcodes que el KM espera recibir en el flujo actual. El CPU/KS usan el protocolo **nuevo** con header de 8 bytes, no este. Esto es el motivo de la migración BLOQUEANTE (ver [sección 3.3](#33-integración-con-otros-módulos)).

---

## 2. Interacción con los otros módulos

### 2.1 Diagrama de conexiones

```
   [ Kernel Scheduler ]◄──── socket_ks (1, único)
                                ▲
                                │ PROTOCOLO LEGACY (op_code int, sin header)
                                │
                          [ Kernel Memory ]
                          (4 hilos persistentes)
                                ▲
                                │ PROTOCOLO LEGACY
   [ CPUS (N) ]◄────┐
                    │  (server multi-cliente, uno por hilo)
   [ MS (N) ]◄──────┤
                    │
   [ SWAP (1) ]◄────┘  (conexión única, sin handler)
```

### 2.2 KM ↔ Kernel Scheduler (legacy)

| Dirección | Opcode | Payload | Respuesta |
|---|---|---|---|
| KS → KM | `OBTENER_ESPACIO_LIBRE` | (vacío) | `int32_t espacio = 4096` (hardcoded) |
| KS → KM | `CREAR_PROCESO` | `int32_t pid` | `int32_t ok = 0` |

> **Hoy** KS nunca llama al KM con estos opcodes (KS usa protocolo nuevo). Esta tabla documenta lo que el KM **esperaría recibir** si la integración se completara.

### 2.3 KM ↔ CPU (legacy)

| Dirección | Opcode (KM) | Opcode (CPU nuevo) | Payload entrada | Respuesta salida |
|---|---|---|---|---|
| CPU → KM | `OBTENER_INSTRUCCIONES` | `OPCODE_FETCH_INSTRUCTION` | `int32_t pid, pc` | `char[] instruccion` (null-terminated) |
| CPU → KM | `LEER_MEMORIA` | `OPCODE_READ_MEMORY` | `int32_t pid, dir_logica, tam` | `int32_t ok` + `char[] datos` |
| CPU → KM | `ESCRIBIR_MEMORIA` | `OPCODE_WRITE_MEMORY` | `int32_t pid, dir_logica, tam, datos[]` | `int32_t ok` |
| CPU → KM | `GUARDAR_CONTEXTO` | `OPCODE_SAVE_CONTEXT` | `int32_t pid, registros[4]` | `int32_t ok` |
| CPU → KM | `OBTENER_CONTEXTO` | `OPCODE_GET_CONTEXT` | `int32_t pid` | `int32_t registros[4]` |

> **Hoy** el CPU envía el protocolo nuevo. El KM lo rechaza silenciosamente. Esta tabla documenta lo que el KM entiende con el protocolo legacy. La columna "Opcode (CPU nuevo)" muestra el mapeo necesario para la migración.

### 2.4 KM ↔ Memory Stick (legacy)

| Dirección | Opcode | Estado |
|---|---|---|
| MS → KM | (cualquiera) | Solo log de "operación desconocida" |

> El handler `atender_cliente_memory_stick` está **vacío**. No procesa ningún opcode. Solo loguea y desconecta.

### 2.5 KM ↔ SWAP (legacy)

Conexión única establecida pero **no hay handler de opcodes implementado**. El hilo `atender_hilo_swap` solo acepta la conexión y termina.

### 2.6 Flujo de fetch de instrucción (mock actual)

```
1. CPU → KM: "dame instrucción de PID X en PC Y" (OBTENER_INSTRUCCIONES)
2. KM: log "PID: X - Obtener instrucción - PC: Y"
3. KM: obtener_instruccion_por_pc(X, Y) → "SET AX 10" o "SUM AX BX" o "EXIT"
4. KM: log "PID: X - Obtener instrucción: Y - Instrucción: ..."
5. KM → CPU: instrucción como string null-terminated
6. CPU la parsea y ejecuta
```

> **Estado actual:** el CPU usa el protocolo nuevo (`OPCODE_FETCH_INSTRUCTION`), no `OBTENER_INSTRUCCIONES`. Por lo tanto, este flujo **no funciona en la práctica**. Es solo la especificación de lo que el KM implementaría si la migración se completara.

### 2.7 Flujo de STDOUT (mock actual)

```
1. CPU → KM: "lee N bytes de PID X en dir L" (LEER_MEMORIA)
2. KM: log "PID: X - LEER - Dir Física: L - Tamaño: N"
3. KM: mock_leer_memoria() → buffer con 'A' * N
4. KM → CPU: OK + buffer
```

> Mismo problema: el CPU no usa `LEER_MEMORIA` legacy, usa `OPCODE_READ_MEMORY`.

---

## 3. Lo que falta implementar

### 3.1 Funcionalidad core

| Item | Descripción | Prioridad |
|---|---|---|
| **Lectura de instrucciones desde archivo** | Reemplazar el mock `obtener_instruccion_por_pc` con lectura real desde `SCRIPTS_BASEPATH/<path>`. `t_list* obtener_lista_instrucciones(char* path_relativo)` ya está declarado en `operaciones.h:9` pero no implementado. | ALTA |
| **MMU / Traducción lógica → física** | Implementar segmentación: `num_segmento = dir_logica / SEGMENT_MAX_SIZE`, `desplazamiento = dir_logica % SEGMENT_MAX_SIZE`. Tabla de segmentos por PID. | ALTA |
| **Crear/eliminar segmentos (MEM_ALLOC, MEM_FREE)** | Hoy no se manejan opcodes de creación/eliminación de segmentos. | ALTA |
| **Swap real (suspender/dessuspender procesos)** | Hoy `atender_hilo_swap` no procesa opcodes. Implementar `OPCODE_SUSPEND_PROCESS`, `OPCODE_UNSUSPEND_PROCESS`. | ALTA |
| **Compactación** | Cuando una CPU lo pide o cuando el sistema lo decide, compactar memoria. Hoy hay `OPCODE_COMPACT_REQUIRED` declarado pero no implementado. | ALTA |
| **Allocación FIRST/BEST/WORST** | El campo `allocation_strategy` está en el config pero no se usa. Implementar las 3 estrategias. | ALTA |
| **`INSTRUCTION_DELAY` y `COMPACTION_DELAY`** | Declarados en config pero no se aplican. Agregar `usleep()` en los lugares correspondientes. | MEDIA |
| **Broadcast de NEW_MS_INFO a CPUs** | Cuando un MS se conecta, avisar a las CPUs para que lo descubran. Hoy no se hace. | MEDIA |
| **Handler de MS** | `atender_cliente_memory_stick` está vacío. Implementar opcodes de MS (read/write). | ALTA |
| **Loop en `atender_hilo_*`** | Hoy solo aceptan una conexión y salen. Deberían quedar en `while(1)` aceptando reconexiones (KS o SWAP pueden reiniciarse). | MEDIA |
| **`OPCODE_NEW_MS_AVAILABLE`** | Hoy no se envía a KS. | BAJA |
| **`OPCODE_MEMORY_CORRUPTED`** | Hoy no se implementa el handler. | BAJA |

### 3.2 Robustez y mejoras

| Item | Descripción | Prioridad |
|---|---|---|
| ✅ **Validación de logger NULL** | (`main.c:9-10`): aborta con `EXIT_FAILURE` si no se puede crear el log. | — |
| ✅ **Validación de config NULL** | (`main.c:11-15`): `iniciar_config` retorna NULL; KM valida y aborta. | — |
| **Bug: double-free de `socket_cliente`** | `main.c:62, 83` hace `free(socket_cliente)` después de `pthread_create`, y el hilo `atender_cliente_*` también hace `free(arg)` en `comunicacion.c:140`. **Crashea con abort.** | ALTA |
| **Validación de retorno de `inicializarPuerto`** | Hoy se chequea `if (kernel_memory_stick_fd)`. El problema es que `inicializarPuerto` es la legacy `socket.c` que llama `crear_servidor` que **aborta** en error, así que en la práctica nunca retorna -1. | BAJA |
| **Validación de retorno de `escucharPuerto` (accept)** | Se chequea `-1` parcialmente (`main.c:54, 75`). Mejor log más detallado. | BAJA |
| **Manejo de EINTR** | `recv` y `accept` no reintentan en EINTR. | BAJA |
| **Manejo de señales (SIGINT, SIGTERM)** | No hay handler. Ctrl+C mata sin cleanup. | MEDIA |
| **Race en `atender_peticion_cpu`** | `atender_peticion_cpu` usa variables globales (`aConfig`, `logger`). Si se llama desde múltiples hilos concurrentemente, hay race en `recv` sobre el mismo socket si dos CPUs lo invocaran. | MEDIA |
| **Log al desconectarse un cliente** | En `atender_cliente_cpu` y `atender_cliente_memory_stick` no hay log al cerrarse la conexión (solo si recv retorna -1). | BAJA |
| **`while(1)` en los hilos únicos** | `atender_hilo_kernel_scheduler` y `atender_hilo_swap` solo aceptan una vez. Si KS o SWAP se reinician, KM no los vuelve a aceptar. | MEDIA |

### 3.3 Integración con otros módulos

| Item | Descripción | Prioridad |
|---|---|---|
| **Migrar KM al protocolo nuevo** | KM usa protocolo legacy (opcodes como `OBTENER_INSTRUCCIONES=1`, `LEER_MEMORIA=3`). CPU/KS usan protocolo nuevo (header de 8 bytes, `OPCODE_FETCH_INSTRUCTION=0x0301`). **No se van a entender.** | **BLOQUEANTE** |
| **Opcodes a migrar** | Mapeo del lado de KM: `OBTENER_INSTRUCCIONES` → `OPCODE_FETCH_INSTRUCTION`; `LEER_MEMORIA` → `OPCODE_READ_MEMORY`; `ESCRIBIR_MEMORIA` → `OPCODE_WRITE_MEMORY`; `GUARDAR_CONTEXTO` → `OPCODE_SAVE_CONTEXT`; `OBTENER_CONTEXTO` → `OPCODE_GET_CONTEXT`; `OBTENER_ESPACIO_LIBRE` → sin equivalente nuevo (eliminar); `CREAR_PROCESO` → `OPCODE_CREATE_PROCESS`. | **BLOQUEANTE** |
| ✅ **KS ya está migrado** | — | — |
| **Migrar `memory_stick` al protocolo nuevo** | MS usa el handshake magic 99, `handshake_server/cliente` legacy. | **BLOQUEANTE** |
| **Coordinación de MS discovery** | Hoy KM no notifica a CPUs cuando un MS se conecta. Falta implementar. | MEDIA |
| **Coordinación con SWAP** | Hoy el hilo de SWAP solo acepta la conexión y sale. | MEDIA |
| **Coordinación con I/O** | KM no interactúa con I/O directamente; pasa por KS. | — |

### 3.4 Testing y logging

| Item | Descripción | Prioridad |
|---|---|---|
| **Tests de mocks** | Hoy los mocks son globales; no hay forma de testear sin correr el módulo entero. | BAJA |
| **Tests de integración con CPU/KS** | Simular las conexiones y validar el flujo de opcodes. | BAJA |
| **Logs obligatorios del spec** | `"## PID: X - FETCH - Program Counter: N"`. Hoy KM usa `"## PID: %d - Obtener instrucción - PC: %d"`. Diferente formato. | BAJA |

---

## 4. Resumen ejecutivo

| Categoría | Items | Estado |
|---|---|---|
| Funcionalidad core del KM | 11 | Casi todo mockeado, lectura de instrucciones y MMU son lo más crítico |
| Robustez | 9 | 2 implementados, 7 pendientes (incluye 1 bug ALTA de double-free) |
| Integración con otros módulos | 6 | **3 BLOQUEANTES** (KM, MS) — KS ya migrado |
| Testing/logs | 3 | Logging parcial, sin tests |

**El KM está en un estado temprano de desarrollo.** El flujo básico CPU↔KM funcionaría con mocks, pero el módulo completo requiere:
- Reemplazar todos los mocks con lógica real.
- Migrar al protocolo nuevo para integrarse con CPU/KS.
- Implementar SWAP, compactación, MMU.
- Corregir el bug de double-free antes de la migración.

---

## 6. Robustez implementada

### 6.1 Validaciones de inicialización

- ✅ **Logger NULL** (`main.c:9-10`): si `iniciar_logger` retorna NULL (no se puede crear `tp_requiemSO.log`), se aborta con `EXIT_FAILURE`.
- ✅ **Config NULL** (`main.c:11-15`): si `iniciar_config` retorna NULL (archivo no existe), se destruye el logger y se aborta con `EXIT_FAILURE`.

### 6.2 Bugs conocidos pendientes

- **Double-free de `socket_cliente`**: `main.c:62, 83` hace `free(socket_cliente)` después de `pthread_create`, y los hilos `atender_cliente_*` también hacen `free(arg)` en `comunicacion.c:140`. **Crashea con abort.** Prioridad ALTA — debe corregirse antes de la migración al protocolo nuevo.

Los demás items de robustez están pendientes (ver [sección 3.2](#32-robustez-y-mejoras)).

---

## 5. Archivos del módulo

```
kernel_memory/
├── Makefile
├── settings.mk
├── kernel_memory.config
├── bin/                      # Binario compilado
├── obj/                      # Objetos intermedios
└── src/
    ├── main.c                # Inicialización, lanzador de 4 hilos
    ├── main.h                # Prototipos de los hilos
    ├── comunicacion.c         # atender_*_cliente, atender_peticion_*
    ├── comunicacion.h         # op_code enum, declaraciones
    ├── operaciones.c          # Mocks de operaciones de memoria
    ├── operaciones.h          # Prototipos de operaciones
    ├── utils.c                # cargar_configuracion_memory
    └── utils.h                # t_config_kernel_memory
```

**Notas arquitectónicas**:
- Usa `<utils/socket.h>` legacy (no `<utils/comunicacion_utils.h>`). El protocolo actual es el viejo (`op_code` enum sin header).
- **Multi-threaded**: cada cliente atendido (CPU, MS) corre en su propio hilo con `pthread_detach`. Los hilos únicos (KS, SWAP) solo aceptan una conexión y salen.
- Los "mocks" en `operaciones.c` son globales; cualquier refactor a lógica real debe mantener la misma signatura.
- Hay un **bug de double-free** en `servidor_cpu`/`servidor_memory_stick`: el main hace `free(socket_cliente)` después de `pthread_create` y el hilo también hace `free(arg)`. Debe corregirse antes de migrar al protocolo nuevo.
- **No hay tests automatizados** ni suite de integración.
- `t_config_kernel_memory` y `aConfig` son globales (declarados en `utils.h`); se accede desde múltiples hilos sin sincronización (race condition latente).
