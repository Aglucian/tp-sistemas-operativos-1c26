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
| `SET` | `SET <Registro> <Valor>` | Asigna literal al registro. Soporta `SET PC N` (salto directo) |
| `SUM` | `SUM <Reg Dest> <Reg Orig>` | Suma registro origen al destino |
| `SUB` | `SUB <Reg Dest> <Reg Orig>` | Resta registro origen al destino |
| `JNZ` | `JNZ <Registro> <Instrucción>` | Si registro != 0, salta PC a la instrucción indicada |
| `MOV_IN` | `MOV_IN <Registro Datos>` | Lee uint32 del MS en dirección `ctx->si`, lo guarda en el registro |
| `MOV_OUT` | `MOV_OUT <Registro Datos>` | Escribe el valor del registro en el MS en dirección `ctx->di` |
| `COPY_MEM` | `COPY_MEM <Registro Tamaño>` | Copia N bytes desde `ctx->si` a `ctx->di` en el MS |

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
| **MMU / Traducción lógica → física** | El spec define segmentación: `num_segmento = floor(dir_logica / SEGMENT_MAX_SIZE)`, `desplazamiento = dir_logica % SEGMENT_MAX_SIZE`. Hoy `MOV_IN`/`MOV_OUT`/`COPY_MEM`/`STDOUT`/`STDIN` pasan `si`/`di` como dirección física directa. Falta opcode a KM para pedir la tabla de segmentos y MMU local en CPU. | ALTA |
| **Detección de SEG_FAULT** | Si `desplazamiento + tam > tam_segmento`, devolver proceso con motivo `"SEG_FAULT"`. Hoy no se chequea nada. Depende del MMU. | ALTA |
| **Selección de MS en `lista_ms`** | Hoy siempre usa el primero. Falta decidir e implementar: round-robin, hash por dirección, etc. | MEDIA |
| **Spanning de MS** | El spec dice: "Será responsabilidad del grupo dividir estas peticiones de acuerdo a los diferentes Memory Sticks involucrados". Hoy solo se opera sobre un MS. Falta dividir read/write si cruza límites de MS. | MEDIA |
| **Operandos con registro en SET/JNZ** | Hoy: solo literales. Si se requiere `SET AX BX` o `JNZ AX BX`, agregar. | BAJA (decisión de diseño) |

### 3.2 Robustez y mejoras

| Item | Descripción | Prioridad |
|---|---|---|
| **Race en `cpu_check_interrupt`** | Consume cualquier opcode que llegue (no solo INTERRUPT). Si llega `EXECUTE_PROCESS` mid-ejecución, se descarta. Filtrar para que solo consuma `OPCODE_INTERRUPT`, o manejar el caso. | MEDIA |
| **Bucle de MS discovery** | 10 intentos de 100 ms = 1 segundo. No garantiza que KM haya mandado todos los `NEW_MS_INFO`. Hacer más robusto. | BAJA |
| **Validación de logger NULL** | `iniciar_logger` retorna NULL si no puede crear el archivo. El código sigue con logger NULL. Validar y abortar limpiamente. | BAJA |
| **Validación de config NULL** | `iniciar_config` hace `abort()` adentro. No es elegante, pero funciona. | BAJA |
| **Manejo de señales (SIGINT, SIGTERM)** | Hoy no hay handler. Ctrl+C mata sin cleanup. | MEDIA |
| **Cierre limpio en error de conexión** | Si KM o KS se desconectan mid-ejecución, puede quedar estado inconsistente. Cleanup garantizado. | MEDIA |
| **`cpu_check_interrupt` con EINTR** | Si `recv(... MSG_PEEK \| MSG_DONTWAIT)` retorna error que no es EAGAIN/EWOULDBLOCK, el código cae a `recibir_mensaje` que es bloqueante. Manejar EINTR y otros errores. | BAJA |

### 3.3 Integración con otros módulos

| Item | Descripción | Prioridad |
|---|---|---|
| **Migrar `kernel_memory` al protocolo nuevo** | `kernel_memory/src/comunicacion.c` aún usa el protocolo viejo (`OBTENER_INSTRUCCIONES` = 0). CPU usa el protocolo nuevo (`OPCODE_FETCH_INSTRUCTION` = `0x0301`). No se van a entender. | **BLOQUEANTE** |
| **Migrar `kernel_scheduler` al protocolo nuevo** | KS también usa protocolo viejo (handshake magic 99, `recibir_operacion`). CPU usa el protocolo nuevo. | **BLOQUEANTE** |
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
| Funcionalidad core del CPU | 5 | 1 implementado (decode+execute básico), 4 pendientes (MMU, SEG_FAULT, selección MS, spanning) |
| Robustez | 7 | Ninguno implementado |
| Integración con otros módulos | 4 | **3 BLOQUEANTES** — el CPU no puede hablar con KM/KS/MS hasta migrarlos al protocolo nuevo |
| Testing/logs | 3 | Logging parcial, sin tests |

**El CPU está listo en su mayor parte para correr en aislamiento**, pero **no se puede integrar con el resto del sistema** hasta migrar los demás módulos al protocolo nuevo de comunicación.

---

## 5. Archivos del módulo

```
cpu/
├── Makefile
├── cpu.config
├── bin/                    # Binario compilado
├── obj/                    # Objetos intermedios
└── src/
    ├── main.c              # Bucle principal, inicialización, cleanup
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
