# Módulo Kernel Scheduler — Funcionamiento y Estado

> Documentación técnica del módulo Kernel Scheduler. Describe la implementación actual, su interacción con los demás módulos y lo que falta para completarlo.

---

## 1. Funcionamiento interno

### 1.1 Inicialización (`main.c`)

1. **Parseo de argumentos de línea de comandos**: `[archivo_config] [proceso_inicial]`. Requiere ambos argumentos; aborta con `EXIT_FAILURE` si no se pasa el proceso inicial.

2. **Creación del logger** (`kernel_scheduler.log`).

3. **Carga de configuración**: Lee el `.config` con IPs, puertos, algoritmo de planificación, quantum, etc. Campos esperados:
   - `IP_KERNEL_MEMORY`, `PUERTO_KERNEL_MEMORY` — dirección de KM
   - `PUERTO_CPU` — puerto donde escuchan las CPUs
   - `PUERTO_IO` — puerto donde escucha I/O
   - `PLANIFICATION_ALGORITHM` — `RR`, `FIFO` o `CMN`
   - `QUEUES_ALGORITHMS` — array de algoritmos por cola (para CMN)
   - `RR_QUANTUM` — quantum en milisegundos
   - `QUEUE_PREEMPTION` — `TRUE`/`FALSE`
   - `SUSPENSION_TIMEOUT` — tiempo antes de suspender un proceso bloqueado
   - `LOG_LEVEL` — nivel de log

4. **Inicialización de estructuras**:
   - Colas: `cola_new`, `cola_ready`, `cola_exec`, y `queues_quantity` colas multinivel en `colas_ready_multinivel[]`.
   - Lista de CPUs conectadas: `cpus`.
   - Mutexes: `mutex_cola_new`, `mutex_cola_ready`, `mutex_cola_exec`, `mutex_init_procesos`, `mutex_cpus`, `mutex_kernel_memory`, y `mutex_cola_ready_multinivel[]`.
   - Semáforos: `sem_procesos_en_new`, `sem_procesos_en_ready`, `sem_cpus_disponibles`.

5. **Conexión a Kernel Memory**:
   - `crear_conexion(ip_kernel_memory, puerto_kernel_memory)`.
   - Envía handshake con `OP_HANDSHAKE_KS` (sin payload de identificación).
   - Espera `OP_ACK`.

6. **Creación de procesos iniciales** (hardcodeados en `main.c`):
   - `crear_proceso(argv[2], 0)` — proceso inicial con prioridad 0.
   - `crear_proceso("proceso_b", 2)`.
   - `crear_proceso("proceso_c", 1)`.

7. **Lanzamiento de hilos**:
   - `planificador_largo_plazo` — mueve procesos de NEW a READY.
   - `planificador_corto_plazo` — asigna CPUs y manda `EXECUTE_PROCESS`.
   - `servidor_cpu` — acepta conexiones de CPUs, hace handshake, lanza hilo `manejar_cpu` por CPU.

8. **`pthread_join`** de los 3 hilos (espera bloqueante).

### 1.2 Bucle principal

El KS no tiene un único bucle como el CPU. Tiene **3 hilos persistentes** + **N hilos `manejar_cpu`** (uno por CPU conectada) + **M hilos `timer_quantum`** (uno por proceso en EXEC con quantum aplicable).

```
main (espera join)
├── planificador_largo_plazo
│   while (1):
│     sem_wait(sem_procesos_en_new)
│     pop(cola_new)            # mutex_cola_new
│     cambiar_estado(READY)
│     encolar_proceso_en_ready(proceso)
│     sem_post(sem_procesos_en_ready)
│
├── planificador_corto_plazo
│   while (1):
│     sem_wait(sem_procesos_en_ready)
│     sem_wait(sem_cpus_disponibles)
│     proceso = proximo_proceso_a_ejecutar()
│     cpu     = asignar_cpu_libre(proceso)
│     cambiar_estado(EXEC)
│     agregar_a(cola_exec)
│     enviar_mensaje(cpu.socket, EXECUTE_PROCESS, {pid})
│     if aplica_quantum(proceso):
│       crear hilo timer_quantum
│
└── servidor_cpu
    while (1):
      socket_cpu = accept()        # sobre PUERTO_CPU
      opcode, payload, size = recibir_mensaje()
      if opcode != HANDSHAKE_CPU_KS:  # log error, close
      enviar_mensaje(OP_ACK)
      t_cpu.cpu_id = payload.cpu_id
      t_cpu.socket = socket_cpu
      t_cpu.proceso_ejecutando = NULL
      agregar_a(cpus)
      sem_post(sem_cpus_disponibles)
      crear hilo manejar_cpu (pthread_detach)

manejar_cpu (uno por CPU, detached)
  while (1):
    if recibir_mensaje <= 0:
      log "CPU X Desconectada"
      remover_de(cpus), close, free, break
    if opcode == PROCESS_RETURNED:
      motivo = payload.motivo
      switch(motivo):
        EXIT | SEG_FAULT  → finalizar_proceso
        QUANTUM           → devolver_a_ready
        PREEMPTION        → devolver_a_ready
        COMPACTATION      → devolver_a_ready
        otro              → log warning

timer_quantum (uno por proceso con quantum, detached)
  sleep(rr_quantum * 1000)
  if cpu.sigue_ejecutando(proceso):
    enviar_mensaje(cpu.socket, INTERRUPT, {tipo=QUANTUM})
  free(args)
```

### 1.3 Estados de proceso (`t_estado`)

```c
typedef enum {
    NEW,                  // recién creado, esperando admisión
    READY,                // listo para ejecutar
    EXEC,                 // ejecutando en una CPU
    BLOCKED,              // esperando I/O
    SUSPENDED_BLOCKED,    // bloqueado + swappeado a disco
    SUSPENDED_READY,      // listo + swappeado a disco
    EXIT_PROCESS          // terminado
} t_estado;
```

### 1.4 Algoritmos de planificación

| Algoritmo | Descripción |
|---|---|
| `RR` | Round Robin — todos los procesos tienen quantum global. |
| `FIFO` | First In First Out — sin quantum, ejecutan hasta bloquearse o terminar. |
| `CMN` | Colas Multinivel — N colas, cada una con su algoritmo (`QUEUES_ALGORITHMS`). El planificador corto recorre las colas en orden de prioridad y saca el primero. Si `QUEUE_PREEMPTION=TRUE`, las colas más prioritarias pueden抢占 a las menos prioritarias. |

**Aplicación de quantum por algoritmo** (`aplica_quantum`):
- `RR` → siempre true.
- `CMN` → true solo si la cola del proceso usa RR.
- `FIFO` → false.

### 1.5 Estructura `t_pcb`

```c
typedef struct {
    int        pid;
    t_estado   estado;
    int        prioridad_actual;
    int        prioridad_inicial;
    time_t     tiempo_estado;  // timestamp del último cambio de estado
} t_pcb;
```

### 1.6 Estructura `t_cpu`

```c
typedef struct {
    char    id[MAX_CPU_ID_LEN];  // identificador de la CPU
    int     socket;              // fd del socket con la CPU
    t_pcb*  proceso_ejecutando;  // NULL si está libre
} t_cpu;
```

### 1.7 Estructura `t_args_quantum`

```c
typedef struct {
    t_cpu*  cpu;
    t_pcb*  proceso;
} t_args_quantum;
```

Pasada como `void*` al hilo `timer_quantum`. Se libera al finalizar.

---

## 2. Interacción con los otros módulos

### 2.1 Diagrama de conexiones

```
                    [ Kernel Memory ] ◄──── socket_km (1)
                          ▲
                          │ OPCODES (CREATE_PROCESS, READ_MEM, etc.)
                          │
   [ CPUS (N) ]◄──── [ Kernel Scheduler ] ──── (no socket con I/O implementado)
   (socket_cpu      │
    cada una)        ├── servidor_cpu (acepta conexiones)
                     ├── manejar_cpu (uno por CPU)
                     ├── planificador_largo_plazo
                     ├── planificador_corto_plazo
                     └── timer_quantum (uno por proceso con quantum)
```

### 2.2 KS ↔ Kernel Memory (`conexion_kernel_memory`)

| Dirección | Opcode | Payload |
|---|---|---|
| KS → KM | `OP_HANDSHAKE_KS` | (vacío) |
| KS → KM | `OPCODE_CREATE_PROCESS` | `t_crear_proceso{pid, prioridad, path_length, path}` |
| KS → KM | `OPCODE_FINISH_PROCESS` | `t_finalizar_proceso{pid}` |
| KS → KM | `OPCODE_SUSPEND_PROCESS` | `t_suspender_proceso{pid}` |
| KS → KM | `OPCODE_UNSUSPEND_PROCESS` | `t_dessuspender_proceso{pid}` |
| KS → KM | `OPCODE_READ_MEMORY` | `t_leer_memoria{pid, dir_logica, tamanio}` |
| KS → KM | `OPCODE_WRITE_MEMORY` | `t_escribir_memoria{pid, dir_logica, tamanio, datos[]}` |
| KS → KM | `OPCODE_COMPACT_ACK` | (vacío) |
| KM → KS | `OP_ACK` | (vacío) |
| KM → KS | `OPCODE_UNSUSPEND_RESULT` | `t_dessuspender_resultado{pid, exito}` |
| KM → KS | `OPCODE_READ_MEMORY_RSP` | `t_leer_memoria_respuesta{tamanio, datos[]}` |
| KM → KS | `OPCODE_COMPACT_REQUIRED` | `t_compact_required{pid, seg_id, tam}` |
| KM → KS | `OPCODE_COMPACT_FINISHED` | (vacío) |
| KM → KS | `OPCODE_MEMORY_CORRUPTED` | (vacío) |
| KM → KS | `OPCODE_NEW_MS_AVAILABLE` | (vacío) |

### 2.3 KS ↔ CPUs (`socket_cpu` por CPU, server en `PUERTO_CPU`)

| Dirección | Opcode | Payload |
|---|---|---|
| CPU → KS | `OPCODE_HANDSHAKE_CPU_KS` | `t_cpu_identificacion{cpu_id}` |
| CPU → KS | `OPCODE_PROCESS_RETURNED` | `t_proceso_devuelto{pid, motivo}` |
| KS → CPU | `OP_ACK` | (vacío) |
| KS → CPU | `OPCODE_EXECUTE_PROCESS` | `t_ejecutar_proceso{pid}` |
| KS → CPU | `OPCODE_INTERRUPT` | `t_interrupcion{tipo}` |
| KS → CPU | `OPCODE_WAIT_PROCESS` | (vacío) |

**Motivos válidos de `PROCESS_RETURNED`** (manejados en `manejar_cpu`):
- `"EXIT"` — proceso terminó
- `"SEG_FAULT"` — acceso fuera de segmento
- `"INTERRUPT_QUANTUM"` — fin de quantum
- `"INTERRUPT_PREEMPTION"` — proceso más prioritario抢占
- `"INTERRUPT_COMPACTATION"` — compactación de memoria

### 2.4 KS ↔ I/O (módulo I/O)

- KS expone `PUERTO_IO` en el config.
- **No hay implementación actual de servidor I/O en el código.**
- Cuando se implemente, recibirá `OPCODE_HANDSHAKE_IO` y manejará operaciones de I/O.

### 2.5 Flujo de un proceso desde KS

```
1. crear_proceso(path, prio)
   → malloc t_pcb
   → mutex_init_procesos: pid = init_procesos++
   → estado = NEW, prioridad = prio
   → mutex_cola_new: list_add(cola_new, proceso)
   → sem_post(sem_procesos_en_new)

2. planificador_largo_plazo (hilo):
   sem_wait(sem_procesos_en_new)
   mutex_cola_new: proceso = list_remove(cola_new, 0)
   cambiar_estado(proceso, READY)
   encolar_proceso_en_ready(proceso)
     → si CMN: mutex_cola_ready_multinivel[prio]: list_add
     → sino: mutex_cola_ready: list_add
   sem_post(sem_procesos_en_ready)

3. planificador_corto_plazo (hilo):
   sem_wait(sem_procesos_en_ready)
   sem_wait(sem_cpus_disponibles)
   proceso = proximo_proceso_a_ejecutar()
     → si CMN: recorre colas por prioridad
     → sino: saca primero de cola_ready
   cpu = asignar_cpu_libre(proceso)
     → itera cpus, devuelve la primera con proceso_ejecutando == NULL
   cambiar_estado(proceso, EXEC)
   mutex_cola_exec: list_add(cola_exec, proceso)
   enviar_mensaje(cpu.socket, EXECUTE_PROCESS, {pid})
   if aplica_quantum(proceso):
     crear hilo timer_quantum

4. CPU ejecuta el proceso (ver documentacion/modulos/cpu/README.md)

5. CPU devuelve con motivo (PROCESS_RETURNED)
   manejar_cpu:
     switch(motivo):
       EXIT|SEG_FAULT → finalizar_proceso
       QUANTUM        → devolver_a_ready
       PREEMPTION     → devolver_a_ready
       COMPACTATION   → devolver_a_ready
     sem_post(sem_cpus_disponibles)

6. Si devolver_a_ready: → cola READY (vuelve a paso 3)
   Si finalizar: enviar FINISH_PROCESS a KM, free(proceso)
```

### 2.6 Flujo de un Quantum expirado

```
1. planificador_corto_plazo manda EXECUTE_PROCESS al CPU (paso 3 arriba)
2. Crea timer_quantum (hilo detached) con sleep(rr_quantum * 1000)
3. CPU ejecuta instrucciones
4. timer_quantum despierta:
   mutex_cpus: if (cpu.proceso_ejecutando == proceso):
     enviar_mensaje(cpu.socket, OPCODE_INTERRUPT, {tipo=QUANTUM})
   mutex_cpus: unlock
5. CPU recibe interrupt, guarda contexto, devuelve proceso con motivo "INTERRUPT_QUANTUM"
6. manejar_cpu: motivo == "INTERRUPT_QUANTUM" → devolver_a_ready
```

### 2.7 Flujo de suspensión por timeout

**(Actualmente no implementado en `planificacion.c` — pendiente.)**

El diseño sería:
```
1. Proceso pasa a BLOCKED (e.g., por STDOUT/STDIN/SLEEP)
2. Long-term scheduler (o un hilo aparte) monitorea tiempo_en_BLOCKED
3. Si tiempo > suspension_timeout:
   enviar_mensaje(KM, OPCODE_SUSPEND_PROCESS, {pid})
   cambiar_estado(SUSPENDED_BLOCKED)
4. Cuando KM confirma, el proceso se considera swappeado
```

---

## 3. Lo que falta implementar

### 3.1 Funcionalidad core

| Item | Descripción | Prioridad |
|---|---|---|
| **`OPCODE_CREATE_PROCESS`** | Handler para cuando una CPU hace `INIT_PROC` y KM le avisa al KS que cree el proceso hijo. Hoy el opcode está definido pero no se recibe. | ALTA |
| **`OPCODE_UNSUSPEND_RESULT`** | Handler de respuesta de KM a `OPCODE_UNSUSPEND_PROCESS`. Hoy no se maneja. | ALTA |
| **`OPCODE_COMPACT_REQUIRED`** | Cuando KM pide compactación, KS debe mandar `OPCODE_INTERRUPT{tipo=COMPACTATION}` a todas las CPUs y bloquearlas. Hoy no se implementa. | ALTA |
| **`OPCODE_READ_MEMORY`/`READ_MEMORY_RSP`** | Handler para STDOUT (CPU → KS → KM). KS lee memoria, devuelve al CPU. Hoy no se implementa. | ALTA |
| **`OPCODE_WRITE_MEMORY`** | Handler para STDIN (CPU → KS → KM). KS escribe en memoria. Hoy no se implementa. | ALTA |
| **`OPCODE_NEW_MS_AVAILABLE`** | Cuando KM informa que hay un nuevo MS, KS debe notificar a las CPUs. Hoy no se implementa. | MEDIA |
| **`OPCODE_MEMORY_CORRUPTED`** | Handler de error de memoria. KS debe finalizar procesos afectados. Hoy no se implementa. | MEDIA |
| **Manejo del módulo I/O** | Servidor I/O en `PUERTO_IO`. Hoy `PUERTO_IO` está en el config pero no se implementa el accept. | ALTA |
| **Long-term scheduler con suspension_timeout** | Hilo que vigila tiempo en BLOCKED y suspende a SWAP. | ALTA |
| **Preemption en CMN** | Si `QUEUE_PREEMPTION=TRUE`, las CPUs ejecutando en colas menos prioritarias deben ser interrumpidas cuando llega un proceso a una cola más prioritaria. | ALTA |
| **Selección de cola inicial en CMN** | Usar `prioridad_inicial` para decidir a qué cola va el proceso al entrar a READY. | MEDIA |

### 3.2 Robustez y mejoras

| Item | Descripción | Prioridad |
|---|---|---|
| **Validación de logger NULL** | `iniciar_logger` puede retornar NULL. El código sigue con logger NULL. | BAJA |
| **Validación de config NULL** | `iniciar_config` ahora retorna NULL pero el KS no valida. | BAJA |
| **Validación de retorno de `crear_conexion`** | El código actual no chequea bien: `if (conexion_kernel_memory == -1)` está OK, pero `aborta` con `return EXIT_FAILURE` sin cleanup. | BAJA |
| **Validación de retorno de `crear_servidor`** | El `servidor_cpu` no valida que `crear_servidor` retorne un socket válido. | BAJA |
| **Manejo de EINTR** | `recibir_mensaje` y `accept` no reintentan en EINTR. | BAJA |
| **Manejo de señales (SIGINT, SIGTERM)** | No hay handler. Ctrl+C mata sin cleanup. Los hilos `timer_quantum` quedan zombis. | MEDIA |
| **Cleanup al recibir errores en `servidor_cpu`** | Si `accept` falla, no se loguea. | BAJA |
| **Cleanup al recibir errores en `manejar_cpu`** | Si `recibir_mensaje` falla, se libera el CPU pero el proceso queda asignado a la CPU liberada (memory leak de `t_cpu` parcialmente). | MEDIA |

### 3.3 Integración con otros módulos

| Item | Descripción | Prioridad |
|---|---|---|
| ✅ **KS ya está migrado al protocolo nuevo** | Usa `enviar_mensaje`/`recibir_mensaje` con header de 8 bytes, `OP_HANDSHAKE_KS`, `OP_ACK`. | — |
| **Migrar `kernel_memory` al protocolo nuevo** | `kernel_memory/src/comunicacion.c` aún usa el protocolo viejo (`OBTENER_INSTRUCCIONES` = 0). KS usa el protocolo nuevo. No se van a entender. | **BLOQUEANTE** |
| **Migrar `memory_stick` al protocolo nuevo** | MS usa el handshake magic 99, `handshake_server/cliente` legacy. | **BLOQUEANTE** |
| **Coordinar con el módulo I/O** | Hoy no hay servidor I/O en KS. Falta implementar el accept y handshake de I/O. | ALTA |
| **Coordinar con SWAP** | Hoy no hay integración con SWAP. Las suspensiones no se persisten. | ALTA |

### 3.4 Testing y logging

| Item | Descripción | Prioridad |
|---|---|---|
| **Tests unitarios de planificación** | Tests para `proximo_proceso_a_ejecutar`, `aplica_quantum`, `encolar_proceso_en_ready`. | BAJA |
| **Tests de integración con mocks de CPU** | Simular CPUs conectadas y validar el flujo end-to-end. | BAJA |
| **Formato de logs según el spec** | El spec define formatos obligatorios como `"## (PID) - Estado: X"`. Ya se usa este formato en parte, pero no exhaustivamente. | BAJA |

---

## 4. Resumen ejecutivo

| Categoría | Items | Estado |
|---|---|---|
| Funcionalidad core del KS | 10+ | Parcialmente implementado (lo básico funciona, faltan 7+ opcodes y manejo de I/O/SWAP) |
| Robustez | 8 | Ninguno implementado |
| Integración con otros módulos | 5 | KS ya migrado, 2 BLOQUEANTES en KM/MS, I/O y SWAP no implementados |
| Testing/logs | 3 | Logging parcial, sin tests |

**El KS está listo para correr en aislamiento con procesos hardcodeados y planificación FIFO/RR/CMN básica**, pero **faltan muchas opcodes de KM y la integración con I/O y SWAP** para ser completo.

---

## 6. Robustez implementada

**Ninguna robustez implementada todavía.** Ver [sección 3.2](#32-robustez-y-mejoras) para la lista de pendientes.

Cuando se implemente alguno de los items, moverlo aquí con la misma estructura que la sección 6 de `documentacion/modulos/cpu/README.md`.

---

## 5. Archivos del módulo

```
kernel_scheduler/
├── Makefile
├── settings.mk
├── kernel_scheduler.config
├── bin/                      # Binario compilado
├── obj/                      # Objetos intermedios
└── src/
    ├── main.c                # Inicialización, lanzador de hilos
    ├── main.h                # t_config_kernel_scheduler, includes
    ├── comunicacion.c         # servidor_cpu, manejar_cpu, asignar_cpu_libre
    ├── comunicacion.h         # Opcodes KS↔CPU, KS↔KM
    ├── planificacion.c        # Lógica de planificación (largo, corto, quantum)
    ├── planificacion.h        # t_pcb, t_estado, t_args_quantum
    └── hello.h                # Función saludar() decorativa
```

**Notas arquitectónicas**:
- Usa `<utils/comunicacion_utils.h>` para el protocolo nuevo (header de 8 bytes, `enviar_mensaje`/`recibir_mensaje`, `estrechar_mano_cliente`).
- **Multi-threaded**: usa `pthread_mutex_t` y `sem_t` para sincronización. Hay que tener cuidado con el orden de unlock.
- Estructura `t_cpu` mantiene estado por CPU (id, socket, proceso_ejecutando). Lista global `cpus` protegida por `mutex_cpus`.
- Estructura `t_pcb` mantiene estado por proceso (pid, estado, prioridades, tiempo). Las colas (`cola_new`, `cola_ready`, `cola_exec`, `colas_ready_multinivel[]`) están protegidas por sus propios mutexes.
- Las opcodes KS↔KM están en `comunicacion.h` y se implementan en `comunicacion.c` (handler `servidor_cpu` para CPUs) o directamente en `planificacion.c` (cuando KS manda mensajes a KM).
- `socket.h` legacy no se usa. KS ya está 100% migrado al protocolo nuevo.

### Known issues de código

- **Structs KS↔CPU duplicados**: las definiciones de `t_ejecutar_proceso`, `t_tipo_interrupcion`, `t_interrupcion`, `t_proceso_devuelto`, `t_cpu_identificacion`, y los `OPCODE_*` (0x0201-0x0204) están **duplicadas** en `cpu/src/comunicacion.h` y `kernel_scheduler/src/comunicacion.h`. Source of truth: `documentacion/Conexiones/Mensajes-KS-CPU.md`. Cualquier cambio debe sincronizarse en ambos archivos. Ver `documentacion/modulos/cpu/README.md` sección "Known issues de código" para más detalles.
