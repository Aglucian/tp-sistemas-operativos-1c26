# Módulo CPU — Funcionamiento y Estado

> Documentación técnica del módulo CPU. Describe la implementación actual, su interacción con los demás módulos y lo que falta para completarlo.

---

## 1. Funcionamiento interno

### 1.1 Inicialización (`main.c`)

1. **Parseo de argumentos de línea de comandos**: `[archivo_config] [cpu_id]`. Por defecto `cpu.config` y `"CPU_0"`.

2. **Carga de configuración**: Lee el `.config` con IPs y puertos de KM, KS y MS. Campos esperados:
   - `KERNEL_MEMORY_IP`, `KERNEL_MEMORY_PUERTO`, `KERNEL_MEMORY_PUERTO_FIN`
   - `KERNEL_SCHEDULER_IP`, `KERNEL_SCHEDULER_PUERTO`, `KERNEL_SCHEDULER_PUERTO_FIN`
   - `MEMORY_STICK_IP`, `MEMORY_STICK_PUERTO`, `MEMORY_STICK_FIN`

3. **Creación del logger** (`cpu.log`).

4. **Conexión a Kernel Memory**:
   - Prueba puertos en el rango `KERNEL_MEMORY_PUERTO` a `KERNEL_MEMORY_PUERTO_FIN`.
   - Envía handshake con `OPCODE_HANDSHAKE_CPU_KM` + `t_cpu_identificacion{cpu_id}`.
   - Espera `OPCODE_ACK`.

5. **Conexión a Kernel Scheduler**: mismo procedimiento con `OPCODE_HANDSHAKE_CPU_KS`.

6. **Descubrimiento de Memory Sticks**:
   - Polling no bloqueante sobre `socket_km` esperando `OPCODE_NEW_MS_INFO` (10 intentos de 100 ms c/u).
   - Si no recibe ninguno, fallback al MS del archivo de config.

### 1.2 Bucle principal

```c
while (1) {
    // 1) KS le asigna un proceso
    pid = cpu_recibir_proceso(socket_ks);

    // 2) Pedir contexto al KM
    cpu_obtener_contexto(socket_km, pid, &contexto);

    // 3) Ciclo de instrucción por proceso
    while (1) {
        // 3a) Check interrupt (no bloqueante, MSG_PEEK)
        if (llegó interrupción) {
            cpu_guardar_contexto(socket_km, pid, &contexto);
            cpu_devolver_proceso(socket_ks, pid, motivo_interrupt);
            break;
        }

        // 3b) Fetch de instrucción al KM
        instruccion = cpu_fetch_instruccion(socket_km, pid, contexto.pc);

        // 3c) Decodificar y ejecutar
        r = decodificar_y_ejecutar(instruccion, &contexto, &ejec);

        // 3d) Según el resultado:
        //   R_CONTINUAR: contexto.pc++
        //   R_JUMP: PC ya seteado por SET PC o JNZ, no incrementar
        //   R_SYSCALL: syscall enviada a KS, break (esperar nuevo PID)
        //   R_EXIT: EXIT enviado a KS, break
        //   R_ERROR: guardar contexto, devolver EXIT, break
    }
}
```

### 1.3 Decoder (`instrucciones.c` + `instrucciones.h`)

#### Instrucciones locales (resueltas en CPU)

| Mnemónico | Sintaxis | Semántica |
|---|---|---|
| `NOOP` | `NOOP` | No operación |
| `SET` | `SET <Registro> <Operando>` | Asigna el operando al registro. El operando puede ser literal numérico (`SET AX 5`) o nombre de registro (`SET AX BX`). `SET PC N` solo acepta literal (es una instrucción privilegiada). |
| `SUM` | `SUM <Reg Dest> <Reg Orig>` | Suma registro origen al destino |
| `SUB` | `SUB <Reg Dest> <Reg Orig>` | Resta registro origen al destino |
| `JNZ` | `JNZ <Registro> <Operando>` | Si registro != 0, salta PC al operando (que puede ser literal o registro: `JNZ AX 4` o `JNZ AX BX`). |
| `MOV_IN` | `MOV_IN <Registro Datos>` | Lee uint32 del MS en dirección `ctx->si`, lo guarda en el registro. Si el registro destino es de 8 bits (AX/BX/CX/DX), se trunca a 8 bits. |
| `MOV_OUT` | `MOV_OUT <Registro Valor>` | Escribe el valor del registro (4 bytes) en el MS en dirección `ctx->di`. El tamaño es fijo (4 bytes = sizeof(uint32_t)). |
| `COPY_MEM` | `COPY_MEM <Registro Tamaño>` | Copia N bytes desde `ctx->si` a `ctx->di` en el MS. Aplica spanning si el bloque cruza varios MS. |

#### Syscalls (delegan al KS)

| Mnemónico | Sintaxis | Payload a KS |
|---|---|---|
| `MUTEX_CREATE` | `MUTEX_CREATE <Nombre>` | `{pid, nombre_length, nombre}` |
| `MUTEX_LOCK` | `MUTEX_LOCK <Nombre>` | `{pid, nombre_length, nombre}` |
| `MUTEX_UNLOCK` | `MUTEX_UNLOCK <Nombre>` | `{pid, nombre_length, nombre}` |
| `MEM_ALLOC` | `MEM_ALLOC <Seg ID> <Tamaño>` | `{pid, segment_id, tamanio}` |
| `MEM_FREE` | `MEM_FREE <Seg ID>` | `{pid, segment_id}` |
| `SLEEP` | `SLEEP <Tiempo ms>` | `{pid, tiempo_ms}` |
| `STDOUT` | `STDOUT <Reg Dir> <Reg Tamaño>` | `{pid, dir_logica, tamanio}` (operandos resueltos) |
| `STDIN` | `STDIN <Reg Dir> <Reg Tamaño>` | `{pid, dir_logica, tamanio}` (operandos resueltos) |
| `INIT_PROC` | `INIT_PROC <Archivo> <Prioridad>` | `{pid_hijo, prioridad, path_length, path}` |

#### Especial

- `EXIT` — guarda contexto en KM y devuelve proceso al KS con motivo `"EXIT"`.

### 1.4 Registros del contexto (`t_contexto_cpu`)

```c
typedef struct {
    uint32_t pc;      // Program Counter
    uint8_t  ax;      // Registros 8-bit
    uint8_t  bx;
    uint8_t  cx;
    uint8_t  dx;
    uint32_t eax;     // Registros 32-bit
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
    uint32_t si;      // Source Index (dirección lógica)
    uint32_t di;      // Destination Index (dirección lógica)
} __attribute__((packed)) t_contexto_cpu;
```

### 1.5 Selección de MS

Hoy siempre se usa el primer MS de la lista (`_ms_primero` en `instrucciones.c:139`). No hay round-robin ni hash por dirección.

---

## 2. Interacción con los otros módulos

### 2.1 Diagrama de conexiones

```
                          Kernel Scheduler
                                │
                          socket_ks (1)
                                │
                                ▼
   ┌──────────────────────────[ CPU ]──────────────────────────┐
   │                                                           │
   │  socket_km (1)                                            │
   └────────────────────────────┬──────────────────────────────┘
                                │
                                ▼
                       Kernel Memory
                                │
                                │ (NEW_MS_INFO)
                                ▼
                       lista_ms[] (N)
                                │
                ┌───────────────┼───────────────┐
                ▼               ▼               ▼
          [ Memory Stick 1 ][ Memory Stick 2 ]...[ Memory Stick N ]
```

### 2.2 CPU ↔ Kernel Memory (`socket_km`)

| Dirección | Opcode | Payload |
|---|---|---|
| CPU → KM | `OPCODE_HANDSHAKE_CPU_KM` | `t_cpu_identificacion{cpu_id}` |
| CPU → KM | `OPCODE_FETCH_INSTRUCTION` | `t_fetch_instruccion{pid, program_counter}` |
| CPU → KM | `OPCODE_GET_CONTEXT` | `uint32_t pid` |
| CPU → KM | `OPCODE_SAVE_CONTEXT` | `uint32_t pid + t_contexto_cpu` |
| KM → CPU | `OPCODE_ACK` | (vacío) |
| KM → CPU | `OPCODE_INSTRUCTION_RSP` | string C con la instrucción |
| KM → CPU | `OPCODE_CONTEXT_RSP` | `t_contexto_cpu` |
| KM → CPU | `OPCODE_NEW_MS_INFO` | `uint32_t ip_len, uint32_t puerto, char[] ip` |

### 2.3 CPU ↔ Kernel Scheduler (`socket_ks`)

| Dirección | Opcode | Payload |
|---|---|---|
| CPU → KS | `OPCODE_HANDSHAKE_CPU_KS` | `t_cpu_identificacion{cpu_id}` |
| CPU → KS | `OPCODE_PROCESS_RETURNED` | `t_proceso_devuelto{pid, motivo}` |
| CPU → KS | `OPCODE_SYSCALL_*` | payload específico de cada syscall |
| KS → CPU | `OPCODE_ACK` | (vacío) |
| KS → CPU | `OPCODE_EXECUTE_PROCESS` | `t_ejecutar_proceso{pid}` |
| KS → CPU | `OPCODE_INTERRUPT` | `t_interrupcion{tipo}` |
| KS → CPU | `OPCODE_WAIT_PROCESS` | (vacío) |

**Motivos válidos de `PROCESS_RETURNED`**:
- `"EXIT"` — el proceso ejecutó la instrucción `EXIT`
- `"SYSCALL"` — viene seguido del mensaje de syscall específico
- `"INTERRUPT_QUANTUM"` — fin de quantum
- `"INTERRUPT_PREEMPTION"` — proceso más prioritario抢占
- `"INTERRUPT_COMPACTATION"` — compactación de memoria
- `"SEG_FAULT"` — *(definido pero no implementado)*

### 2.4 CPU ↔ Memory Stick (`lista_ms[]`)

| Dirección | Opcode | Payload |
|---|---|---|
| CPU → MS | `OPCODE_HANDSHAKE_CPU_KM` | `t_cpu_identificacion{cpu_id}` |
| CPU → MS | `OPCODE_MS_READ` | `t_ms_leer{direccion_fisica, tamanio}` |
| CPU → MS | `OPCODE_MS_WRITE` | `t_ms_escribir{direccion_fisica, tamanio, datos[]}` |
| MS → CPU | `OPCODE_ACK` | (vacío) |
| MS → CPU | `OPCODE_MS_READ_RSP` | datos leídos |

### 2.5 Flujo de un proceso completo

```
1. KS → CPU: "ejecutá PID 5"          (EXECUTE_PROCESS)
2. CPU → KM: "dame contexto de PID 5" (GET_CONTEXT)
3. KM → CPU: contexto {pc=0, ax=0, ...}
4. CPU → KM: "dame instrucción en PC=0" (FETCH_INSTRUCTION)
5. KM → CPU: "SET AX 5"
6. CPU ejecuta: contexto.ax = 5, pc++ → pc=1
7. CPU → KM: "dame instrucción en PC=1" (FETCH_INSTRUCTION)
8. KM → CPU: "SUM AX BX"
9. CPU ejecuta: contexto.ax += bx
... repite hasta syscall o EXIT ...
10. CPU → KS: "te devuelvo PID 5" (PROCESS_RETURNED con motivo)
```

### 2.6 Flujo de un I/O con STDOUT

```
1. CPU ejecuta "STDOUT AX BX" (operandos en registros)
2. CPU extrae valores: dir_logica = AX, tam = BX
3. CPU → KS: PROCESS_RETURNED(pid=5, "SYSCALL") + OPCODE_SYSCALL_STDOUT(pid, dir, tam)
4. KS bloquea el proceso
5. (eventualmente KS lo desbloquea y vuelve a mandar EXECUTE_PROCESS)
```

### 2.7 Flujo de descubrimiento dinámico de MS

```
1. CPU arranca, se conecta a KM
2. KM manda OPCODE_NEW_MS_INFO (puede llegar antes o después del handshake)
3. CPU hace cpu_conectar_ms(ip, puerto, cpu_id)
4. CPU agrega el socket a lista_ms
5. Si llegan más NEW_MS_INFO después, se agregan más
```

---

## 3. Lo que falta implementar

### 3.1 Funcionalidad core

| Item | Descripción | Prioridad |
|---|---|---|
| ✅ **MMU / Traducción lógica → física** | Implementado. La CPU pide la tabla de segmentos al KM con `OPCODE_SEGMENT_TABLE` (`0x0306`) al inicio de cada proceso, la cachea localmente, y traduce `dir_lógica = num_segmento * SEGMENT_MAX_SIZE + desplazamiento` → `dir_fisica = tabla[num_segmento].base + desplazamiento`. Ver [sección 6.6](#66-mmu-y-segmentación). | — |
| ✅ **Detección de SEG_FAULT** | Implementado. La CPU valida que la dirección Y el bloque completo caigan dentro del segmento antes de cada read/write. Si falla, devuelve el proceso al KS con motivo `"SEG_FAULT"`. | — |
| ✅ **Selección de MS en `lista_ms`** | Implementado con round-robin per-proceso. Cada instrucción toma el siguiente MS del índice del proceso. Si el MS falla, reintenta con el siguiente (hasta 5 veces). | — |
| ✅ **Spanning de MS** | Implementado con estrategia combinada A+B: si el MS conoce su `base` y `tamanio`, divide el bloque en N chunks que entran en N MS vecinos. Si no se puede dividir (gap o sin info), devuelve SEG_FAULT. | — |
| ✅ **Operandos con registro en SET/JNZ** | Implementado. `SET <reg> <operando>` y `JNZ <reg> <operando>` aceptan tanto literal numérico como nombre de registro (`SET AX 5` o `SET AX BX`). Excepción: `SET PC` solo acepta literal (instrucción privilegiada). | — |

### 3.2 Robustez y mejoras

**Implementado** (ver [sección 6](#6-robustez-implementada)):

- ✅ **Validación de logger NULL** — aborta con `EXIT_FAILURE` si no se puede crear el log.
- ✅ **Validación de config NULL** — `iniciar_config` ahora retorna NULL; el CPU valida y aborta.
- ✅ **Manejo de EINTR** — `cpu_check_interrupt` y `cpu_procesar_nuevo_ms` reintentan en EINTR.
- ✅ **`cpu_check_interrupt` con logs por opcode** — warnings específicos para `EXECUTE_PROCESS`, `WAIT_PROCESS`, y opcodes genéricos.
- ✅ **Cierre limpio en error de conexión** — contador de 5 errores consecutivos de `cpu_obtener_contexto`.
- ✅ **Manejo de señales (SIGINT, SIGTERM)** — handler con cleanup completo y `_exit`.

**Pendiente**:

- **Race en `cpu_check_interrupt`**: aunque mejorado con logs, sigue consumiendo cualquier opcode no-INTERRUPT. Falta implementar un buffer de mensajes pendientes.
- **Bucle de MS discovery**: 10 intentos de 100 ms = 1 segundo. No garantiza que KM haya mandado todos los `NEW_MS_INFO`. Hacer más robusto.

### 3.3 Integración con otros módulos

| Item | Descripción | Prioridad |
|---|---|---|
| **Migrar `kernel_memory` al protocolo nuevo** | `kernel_memory/src/comunicacion.c` aún usa el protocolo viejo (`OBTENER_INSTRUCCIONES` = 0). CPU usa el protocolo nuevo (`OPCODE_FETCH_INSTRUCTION` = `0x0301`). No se van a entender. | **BLOQUEANTE** |
| ✅ **Migrar `kernel_scheduler` al protocolo nuevo** | KS ya está migrado al protocolo nuevo (usa `enviar_mensaje`/`recibir_mensaje` con header de 8 bytes, `estrechar_mano_cliente` con `OP_HANDSHAKE_KS`). Ver `documentacion/modulos/kernel_scheduler/README.md`. | — |
| **Migrar `memory_stick` al protocolo nuevo** | MS usa el handshake magic 99, `handshake_server/cliente` legacy. CPU usa `OPCODE_HANDSHAKE_CPU_KM` + header. | **BLOQUEANTE** |
| **Coordinación de MS discovery** | Verificar que KM/KS/MS se comunican en el orden correcto al arrancar. | MEDIA |

### 3.4 Testing y logging

| Item | Descripción | Prioridad |
|---|---|---|
| **Tests unitarios del decoder** | No hay test suite para `decodificar_y_ejecutar`. Tests con instrucciones mock. | BAJA |
| **Formato de logs obligatorios** | El spec pide: `"## PID: X - FETCH - Program Counter: N"`, `"## Interrupción recibida"`. Hoy el formato es ligeramente distinto. | BAJA |
| **`saludar("cpu")`** | `saludar("cpu")` en main.c — decorativo, verificar que `hello.h` lo provee. | BAJA |

---

## 4. Resumen ejecutivo

| Categoría | Items | Estado |
|---|---|---|
| Funcionalidad core del CPU | 5 | 5 implementados (decode+execute, MMU, SEG_FAULT, selección MS, spanning, SET/JNZ con registro) |
| Robustez | 7 | 5 implementados, 2 pendientes (ver [sección 6](#6-robustez-implementada)) |
| Integración con otros módulos | 4 | **2 BLOQUEANTES** (KM, MS) — KS ya está migrado. Ver `documentacion/modulos/kernel_scheduler/README.md` |
| Testing/logs | 3 | Logging parcial, sin tests |

**El CPU está listo en su mayor parte para correr en aislamiento**, pero **no se puede integrar con el resto del sistema** hasta migrar los demás módulos al protocolo nuevo de comunicación.

---

## 6. Robustez implementada

### 6.1 Validaciones de inicialización

- **Logger NULL**: si `iniciar_logger` retorna NULL (no se puede crear `cpu.log`), se aborta con `EXIT_FAILURE`.
- **Config NULL**: si `iniciar_config` retorna NULL (archivo no existe), se loguea error y se aborta limpiamente.

### 6.2 Manejo de errores

- **Contador de errores consecutivos**: si `cpu_obtener_contexto` falla 5 veces seguidas (KM no responde), se aborta el proceso. Esto evita loops infinitos de fallo silencioso.
- **Reintento en EINTR**: en `cpu_check_interrupt` y `cpu_procesar_nuevo_ms`, los `recv` no-bloqueantes se reintentan automáticamente si una señal los interrumpe.
- **Logs por opcode en `cpu_check_interrupt`**: si llega un opcode inesperado mid-ejecución (no es `OPCODE_INTERRUPT`), se loguea warning específico:
  - `OPCODE_EXECUTE_PROCESS` → warning de BUG del KS
  - `OPCODE_WAIT_PROCESS` → warning
  - Otros opcodes → warning genérico con el opcode en hex

### 6.3 Manejo de señales

El CPU captura `SIGINT` (Ctrl+C) y `SIGTERM`. Al recibir una señal:
- Si hay un proceso en ejecución, se guarda el contexto en KM y se devuelve al KS con motivo `"EXIT"`
- Se cierran sockets, se destruye la config y el logger
- Se llama `_exit(EXIT_SUCCESS)`

**Limitaciones conocidas**:
- El handler no es estrictamente async-signal-safe (usa `log_warning`, `config_destroy`, etc.). Aceptable para el scope del TP.
- Hay race condition: si la señal interrumpe una operación de socket en el main thread, el handler puede intentar usar el mismo socket. Aceptable para el scope del TP.

### 6.4 Logs nuevos (casos anómalos)

| Origen | Nivel | Mensaje | Cuándo |
|---|---|---|---|
| `main.c` | `ERROR` | "No se pudo abrir el archivo de configuracion 'X'" | `iniciar_config` retorna NULL |
| `main.c` | `ERROR` | "N errores consecutivos obteniendo contexto de KM. Abortando." | 5 fallos seguidos de `cpu_obtener_contexto` |
| `main.c` | `WARNING` | "Senal N recibida. Limpiando y saliendo." | SIGINT/SIGTERM sin proceso en ejecución |
| `main.c` | `WARNING` | "Senal N: guardando contexto de PID=X antes de salir" | SIGINT/SIGTERM con proceso en ejecución |
| `comunicacion.c` | `WARNING` | "cpu_check_interrupt: OPCODE_EXECUTE_PROCESS recibido mid-ejecucion..." | Opcode inesperado |
| `comunicacion.c` | `WARNING` | "cpu_check_interrupt: OPCODE_WAIT_PROCESS recibido mid-ejecucion..." | Opcode inesperado |
| `comunicacion.c` | `WARNING` | "cpu_check_interrupt: opcode 0xXXXX inesperado mid-ejecucion..." | Opcode genérico |
| `comunicacion.c` | `ERROR` | "cpu_check_interrupt: error en peek (errno=N)" | Error real de socket |
| `herramientas.c` | `stderr` | "Error: no se pudo abrir el archivo de configuracion 'X'" | `config_create` falla |

### 6.5 Cambio de comportamiento en `iniciar_config`

`utils/src/utils/herramientas.c::iniciar_config` antes hacía `abort()` si el archivo no existía. Ahora retorna `NULL` y loguea a `stderr`. Los callers deben validar el retorno:

```c
t_config* config = iniciar_config(ruta);
if (config == NULL) {
    // manejar error
}
```

### 6.6 MMU y segmentación

La CPU implementa **traducción de direcciones lógicas a físicas** usando segmentación. El spec define:

```
num_segmento    = floor(dir_logica / SEGMENT_MAX_SIZE)
desplazamiento  = dir_logica % SEGMENT_MAX_SIZE
dir_fisica      = tabla[num_segmento].base + desplazamiento
```

**Configuración**: `SEGMENT_MAX_SIZE=128` (en `cpu.config`). Debe coincidir con el valor en `kernel_memory.config` (que también usa 128 según las pruebas preliminares del TP). Ambos módulos leen su valor independientemente y lo usan para la traducción de direcciones.

**Protocolo con KM**:
- Opcode `OPCODE_SEGMENT_TABLE` (`0x0306`) en `documentacion/Conexiones/Mensajes-CPU-KM.md` sección 4.
- Al inicio de cada proceso (después de `cpu_obtener_contexto`), la CPU pide la tabla con `cpu_obtener_tabla_segmentos`.
- KM responde con `t_segment_table{pid, cantidad, segmentos[]}`.

**Cache local**: la tabla se guarda en `g_tabla_segmentos` y se pasa a cada instrucción vía `t_ejecucion.tabla_segmentos`. Se libera al final del proceso o ante SIGINT/SIGTERM.

**Validación de bounds**: la CPU verifica que la dirección inicial Y el bloque completo (`tam_bloque` bytes) caigan dentro del segmento. Si no, devuelve el proceso al KS con motivo `"SEG_FAULT"` y termina la ejecución del proceso actual.

**MMU inactiva**: si la CPU no puede obtener la tabla de segmentos (KM no responde o devuelve error), se loguea warning y la MMU queda inactiva. En ese caso, `MOV_IN`/`MOV_OUT`/`COPY_MEM` retornan `SEG_FAULT` inmediatamente. Las instrucciones que no tocan memoria siguen funcionando.

**Limitación conocida**: la CPU cachea la tabla durante toda la ejecución del proceso. Si KM modifica la tabla mid-execution (e.g., compactación), la CPU no se entera. **KM debe enviar `OPCODE_INTERRUPT{tipo=COMPACTATION}`** antes de cualquier compactación, para que la CPU devuelva el proceso y luego reciba la tabla actualizada en el próximo ciclo.

**Logs**: las instrucciones `MOV_IN`/`MOV_OUT`/`COPY_MEM` ahora loguean tanto la dirección lógica como la física:
- `"PID: X - Acción: LEER - Dir. Lógica: L - Dir. Física: F - Valor: V"`
- `"PID: X - Acción: ESCRIBIR - Dir. Lógica: L - Dir. Física: F - Valor: V"`
- `"PID: X - Acción: COPIAR - SI=L (fisica=FS) DI=D (fisica=FD) Tamaño=T"`

---

## 5. Archivos del módulo

```
cpu/
├── Makefile
├── cpu.config
├── bin/                    # Binario compilado
├── obj/                    # Objetos intermedios
└── src/
    ├── main.c              # Bucle principal, inicialización, cleanup, signal handler
    ├── main.h              # Estructura t_config_cpu, includes
    ├── comunicacion.c      # Protocolo CPU↔KM, CPU↔KS, CPU↔MS
    ├── comunicacion.h      # Opcodes, structs, declaraciones
    ├── instrucciones.c     # Decoder + executor
    ├── instrucciones.h     # t_resultado_instruccion, t_ejecucion
    ├── hello.h             # Función saludar() decorativa
    ├── utils.c.disabled    # Código viejo no usado
    └── utils.h.disabled    # Código viejo no usado
```

**Notas arquitectónicas**:
- `t_header` y las funciones genéricas de comunicación (`enviar_mensaje`, `recibir_mensaje`, `crear_conexion`, etc.) vienen de `<utils/comunicacion_utils.h>`.
- `socket.h` legacy se mantiene por compatibilidad con `kernel_memory`, `kernel_scheduler`, `memory_stick`, `swap`. Las funciones legacy (`iniciar_servidor` con `t_handler`, `handshake_server`/`handshake_cliente` con magic 99) coexisten con las nuevas (`lanzar_servidor` con `manejador_conexion_t`, `handshake_servidor`/`handshake_client` con header de 8 bytes).

### Known issues de código

- **Structs KS↔CPU duplicados**: las definiciones de `t_ejecutar_proceso`, `t_tipo_interrupcion`, `t_interrupcion`, `t_proceso_devuelto`, `t_cpu_identificacion`, y los `OPCODE_*` (0x0201-0x0204) están **duplicadas** en `cpu/src/comunicacion.h` y `kernel_scheduler/src/comunicacion.h`. Source of truth: `documentacion/Conexiones/Mensajes-KS-CPU.md`. Cualquier cambio debe sincronizarse en ambos archivos. Ver `documentacion/modulos/ESTADO.md` sección "Plan de migración" para más detalles.
