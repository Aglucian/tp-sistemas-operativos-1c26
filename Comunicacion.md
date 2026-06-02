# Comunicación entre Módulos — Plug & Pray

## 1. Arquitectura de Red

### 1.1 Topología

```
    +──────────────+       +──────────────+
    │     IO 1     │       │     IO N     │
    │  (cliente)   │       │  (cliente)   │
    +──────┬───────+       +──────┬───────+
           │                      │
           │  TCP client          │  TCP client
           ▼                      ▼
    +──────────────────────────────────────+
    │          Kernel Scheduler            │
    │  ┌────────────┐   ┌──────────────┐   │
    │  │ Serv. CPUs │   │ Serv. IOs    │   │
    │  └─────┬──────┘   └──────────────┘   │
    │  ┌─────┴──────────────────────────┐  │
    │  │  Cliente → Kernel Memory       │  │
    │  └──────────────┬─────────────────┘  │
    +─────────────────┼────────────────────+
                      │
                      │ TCP client
                      ▼
    +──────────────────────────────────────────+
    │             Kernel Memory                 │
    │  ┌─────────────────────────────────────┐  │
    │  │  Servidor multihilo                 │  │
    │  │  • Kernel Scheduler                 │  │
    │  │  • CPUs                             │  │
    │  │  • Memory Sticks                    │  │
    │  │  • SWAP                             │  │
    │  └──┬──────┬──────┬────────┬───────────┘  │
    +─────┼──────┼──────┼────────┼──────────────+
          │      │      │        │
          │      │      │        │
    ┌─────┘      │      │        └──────┐
    │            │      │               │
    ▼            ▼      ▼               ▼
  +──────+   +──────+ +──────+      +──────+
  │ CPU 1│   │CPU N │ │MemStk│      │ SWAP │
  │(cli.)│   │(cli.)│ │(cli.)│      │(cli.)│
  +──────+   +──────+ +──────+      +──────+
     │                  │
     │  TCP client      │  TCP server
     ▼                  ▼
  +─────────────────────────────────────+
  │          Memory Stick               │
  │  ┌─────────────────────────────┐    │
  │  │ • Servidor para CPUs        │    │
  │  │ • Cliente de Kernel Memory  │    │
  │  └─────────────────────────────┘    │
  +─────────────────────────────────────+
```

### 1.2 Roles por Módulo

| Módulo | Conexiones iniciadas (cliente) | Conexiones aceptadas (servidor) |
|--------|-------------------------------|--------------------------------|
| Kernel Scheduler | 1 → Kernel Memory | N CPUs + N IO |
| Kernel Memory | — | Kernel Scheduler + N CPUs + N Memory Stick + SWAP |
| CPU | 1 → Kernel Scheduler, 1 → Kernel Memory, N → Memory Sticks | — |
| Memory Stick | 1 → Kernel Memory | N CPUs |
| IO | 1 → Kernel Scheduler | — |
| SWAP | 1 → Kernel Memory | — |

### 1.3 Puerto de Escucha

Cada módulo servidor expone un puerto configurable por archivo de configuración (`PUERTO_ESCUCHA` o similar). Los clientes conocen IP y puerto del servidor al que conectarse también por configuración.

---

## 2. Protocolo General

### 2.1 Header

Toda comunicación utiliza un header de 8 bytes que antecede al payload:

```c
typedef struct {
    uint32_t opcode;       // Código de operación
    uint32_t payload_size; // Tamaño del payload en bytes (sin incluir el header)
} __attribute__((packed)) t_header;
```

### 2.2 Convenio de Serialización

1. Se calcula el tamaño total del mensaje: `sizeof(t_header) + payload_size`
2. Se reserva un buffer contiguo con `malloc(total_size)`
3. Se copia el header al inicio del buffer con `memcpy`
4. Se copian los campos del payload uno tras otro con `memcpy`
5. Se envía todo el buffer con un único `send()`
6. El receptor hace un `recv()` de 8 bytes para obtener el header, luego `recv()` de `payload_size` bytes para el cuerpo

### 2.3 Endianness

Se utiliza little-endian (nativo de x86). No hay conversión de orden de bytes.

### 2.4 Códigos de Operación (Opcodes)

| Rango | Uso |
|-------|-----|
| `0x0001` – `0x00FF` | Handshake e identificación |
| `0x0101` – `0x01FF` | Kernel Scheduler ↔ Kernel Memory |
| `0x0201` – `0x02FF` | Kernel Scheduler ↔ CPU |
| `0x0301` – `0x03FF` | CPU ↔ Kernel Memory |
| `0x0401` – `0x04FF` | CPU ↔ Memory Stick |
| `0x0501` – `0x05FF` | Kernel Memory ↔ Memory Stick |
| `0x0601` – `0x06FF` | Kernel Memory ↔ SWAP |
| `0x0701` – `0x07FF` | Kernel Scheduler ↔ IO |
| `0x0801` – `0x08FF` | Syscalls (CPU → Kernel Scheduler) |
| `0x0901` – `0x09FF` | Notificaciones internas (KM → CPU) |

---

## 3. Mensajes

A continuación se definen todas las estructuras de datos y opcodes para cada par de módulos.

> Todas las estructuras están declaradas como `__attribute__((packed))` para evitar padding.

### 3.1 Handshake

#### 3.1.1 Kernel Scheduler → Kernel Memory

```c
#define OPCODE_HANDSHAKE_KS      0x0001
// Payload: vacío (solo header)
```

**Flujo:** Kernel Scheduler se conecta a Kernel Memory y envía este opcode. Kernel Memory responde con `OPCODE_ACK` (payload vacío).

#### 3.1.2 CPU → Kernel Memory

```c
#define OPCODE_HANDSHAKE_CPU_KM  0x0002
#define MAX_CPU_ID_LEN           32

typedef struct {
    char cpu_id[MAX_CPU_ID_LEN];
} __attribute__((packed)) t_cpu_identificacion;
```

#### 3.1.3 CPU → Kernel Scheduler

```c
#define OPCODE_HANDSHAKE_CPU_KS  0x0003

typedef struct {
    char cpu_id[MAX_CPU_ID_LEN];
} __attribute__((packed)) t_cpu_identificacion;
```

#### 3.1.4 IO → Kernel Scheduler

```c
#define OPCODE_HANDSHAKE_IO      0x0004
#define MAX_IO_TYPE_LEN          16

typedef struct {
    char tipo[MAX_IO_TYPE_LEN]; // "STDIN", "STDOUT", "SLEEP"
} __attribute__((packed)) t_io_identificacion;
```

#### 3.1.5 Memory Stick → Kernel Memory

```c
#define OPCODE_HANDSHAKE_MS      0x0005

typedef struct {
    uint32_t tamanio_bytes;
    uint32_t puerto_cpus;        // Puerto donde escucha a las CPUs
} __attribute__((packed)) t_ms_identificacion;
```

#### 3.1.6 SWAP → Kernel Memory

```c
#define OPCODE_HANDSHAKE_SWAP    0x0006

typedef struct {
    uint32_t block_size;
    uint32_t swap_size;
} __attribute__((packed)) t_swap_identificacion;
```

#### 3.1.7 ACK

```c
#define OPCODE_ACK               0x00FF
// Payload: vacío
```

---

### 3.2 Kernel Scheduler ↔ Kernel Memory

Canal: conexión directa KS → KM (KS es cliente, KM es servidor).

#### 3.2.1 Creación de Proceso

```c
#define OPCODE_CREATE_PROCESS    0x0101

typedef struct {
    uint32_t pid;
    uint32_t prioridad;
    uint32_t path_length;
    char     path[];           // path_length bytes (sin null terminator)
} __attribute__((packed)) t_crear_proceso;
```

**Respuesta (KM → KS):** `OPCODE_ACK`

#### 3.2.2 Creación de Segmento

```c
#define OPCODE_CREATE_SEGMENT    0x0102

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_crear_segmento;
```

**Respuesta exitosa (KM → KS):** `OPCODE_ACK`

**Respuesta con compactación (KM → KS):**
```c
#define OPCODE_COMPACT_REQUIRED  0x0109

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_compact_required;
```

#### 3.2.3 Eliminación de Segmento

```c
#define OPCODE_DELETE_SEGMENT    0x0103

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
} __attribute__((packed)) t_eliminar_segmento;
```

#### 3.2.4 Suspensión de Proceso

```c
#define OPCODE_SUSPEND_PROCESS   0x0104

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_suspender_proceso;
```

#### 3.2.5 Des-suspensión de Proceso

```c
#define OPCODE_UNSUSPEND_PROCESS 0x0105

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_dessuspender_proceso;
```

**Respuesta (KM → KS):**
```c
#define OPCODE_UNSUSPEND_RESULT  0x0106

typedef struct {
    uint32_t pid;
    uint8_t  exito;       // 1 = éxito, 0 = no hay espacio
} __attribute__((packed)) t_dessuspender_resultado;
```

#### 3.2.6 Finalización de Proceso

```c
#define OPCODE_FINISH_PROCESS    0x0107

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_finalizar_proceso;
```

#### 3.2.7 Lectura de Datos (KS → KM)

```c
#define OPCODE_READ_MEMORY       0x0108

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_leer_memoria;
```

**Respuesta (KM → KS):**
```c
#define OPCODE_READ_MEMORY_RSP   0x0109

typedef struct {
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_leer_memoria_respuesta;
```

#### 3.2.8 Escritura de Datos (KS → KM)

```c
#define OPCODE_WRITE_MEMORY      0x010A

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_escribir_memoria;
```

#### 3.2.9 Compactación — Inicio

```c
#define OPCODE_START_COMPACT     0x010B
// Payload: vacío — KS responde desalojando todas las CPUs
```

**KS → KM (cuando todas las CPUs desalojaron):**
```c
#define OPCODE_COMPACT_ACK       0x010C
// Payload: vacío — KM procede a compactar
```

#### 3.2.10 Compactación — Fin

```c
#define OPCODE_COMPACT_FINISHED  0x010D
// Payload: vacío — KS puede re-planificar
```

#### 3.2.11 Memoria Corrupta

```c
#define OPCODE_MEMORY_CORRUPTED  0x010E
// Payload: vacío — KS ejecuta BSOD
```

#### 3.2.12 Nuevo Memory Stick Disponible

```c
#define OPCODE_NEW_MS_AVAILABLE  0x010F
// Payload: vacío — KS intenta des-suspender procesos
```

---

### 3.3 Kernel Scheduler ↔ CPU

Canal: conexión directa CPU → KS (CPU es cliente, KS es servidor).

#### 3.3.1 Ejecutar Proceso (KS → CPU)

```c
#define OPCODE_EXECUTE_PROCESS   0x0201

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_ejecutar_proceso;
```

#### 3.3.2 Interrupción (KS → CPU)

```c
#define OPCODE_INTERRUPT         0x0202

typedef enum {
    INTERRUPT_QUANTUM      = 0,
    INTERRUPT_PREEMPTION   = 1,
    INTERRUPT_COMPACTATION = 2
} t_tipo_interrupcion;

typedef struct {
    uint32_t tipo; // t_tipo_interrupcion
} __attribute__((packed)) t_interrupcion;
```

#### 3.3.3 Proceso Devuelto (CPU → KS)

La CPU devuelve el PID cuando:
- Finalizó (EXIT)
- Se ejecutó una syscall que requiere intervención del KS
- Recibió una interrupción

```c
#define OPCODE_PROCESS_RETURNED  0x0203
#define MAX_MOTIVO_LEN           32

typedef struct {
    uint32_t pid;
    char     motivo[MAX_MOTIVO_LEN]; // "EXIT", "SEG_FAULT",
                                     // "INTERRUPT_QUANTUM",
                                     // "INTERRUPT_PREEMPTION",
                                     // "INTERRUPT_COMPACTATION",
                                     // "SYSCALL", etc.
} __attribute__((packed)) t_proceso_devuelto;
```

**Nota:** Cuando el motivo es `"SYSCALL"`, a continuación se envía el mensaje de syscall correspondiente (ver sección 3.8).

---

### 3.4 CPU ↔ Kernel Memory

Canal: conexión directa CPU → KM (CPU es cliente, KM es servidor).

#### 3.4.1 Obtener Instrucción

```c
#define OPCODE_FETCH_INSTRUCTION 0x0301

typedef struct {
    uint32_t pid;
    uint32_t program_counter;
} __attribute__((packed)) t_fetch_instruccion;
```

**Respuesta (KM → CPU):**
```c
#define OPCODE_INSTRUCTION_RSP   0x0302

typedef struct {
    uint32_t longitud;
    char     instruccion[]; // longitud bytes, null-terminated
} __attribute__((packed)) t_instruccion_respuesta;
```

#### 3.4.2 Obtener Contexto de Ejecución

```c
#define OPCODE_GET_CONTEXT       0x0303

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_obtener_contexto;
```

**Respuesta (KM → CPU):**
```c
#define OPCODE_CONTEXT_RSP       0x0304

typedef struct {
    uint32_t pc;
    uint8_t  ax;
    uint8_t  bx;
    uint8_t  cx;
    uint8_t  dx;
    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
    uint32_t si;
    uint32_t di;
} __attribute__((packed)) t_contexto;
```

**Nota:** La tabla de segmentos se mantiene en KM y no se transfiere a la CPU. La CPU solo trabaja con direcciones lógicas y la MMU traduce usando `SEGMENT_MAX_SIZE`.

#### 3.4.3 Guardar Contexto de Ejecución (CPU → KM)

```c
#define OPCODE_SAVE_CONTEXT      0x0305

typedef struct {
    uint32_t pid;
    uint32_t pc;
    uint8_t  ax, bx, cx, dx;
    uint32_t eax, ebx, ecx, edx;
    uint32_t si, di;
} __attribute__((packed)) t_guardar_contexto;
```

---

### 3.5 CPU ↔ Memory Stick

Canal: conexión directa CPU → MS (CPU es cliente, MS es servidor).

**Descubrimiento de Memory Sticks:** Al conectarse un Memory Stick al Kernel Memory, este notifica a todas las CPUs mediante:

```c
#define OPCODE_NEW_MS_INFO       0x0901

typedef struct {
    uint32_t ip_length;
    uint32_t puerto;
    char     ip[]; // ip_length bytes
} __attribute__((packed)) t_nuevo_ms_info;
```

La CPU entonces establece una conexión TCP al Memory Stick indicado.

#### 3.5.1 Lectura

```c
#define OPCODE_MS_READ           0x0401

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
} __attribute__((packed)) t_ms_leer;
```

**Respuesta (MS → CPU):**
```c
#define OPCODE_MS_READ_RSP       0x0402

typedef struct {
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_ms_leer_respuesta;
```

#### 3.5.2 Escritura

```c
#define OPCODE_MS_WRITE          0x0403

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_ms_escribir;
```

**Respuesta (MS → CPU):** `OPCODE_ACK`

---

### 3.6 Kernel Memory ↔ Memory Stick

Canal: la conexión existente que inició MS → KM (MS es cliente, KM es servidor). KM reutiliza el mismo socket para enviar comandos.

Opcodes idénticos a la sección 3.5 con códigos distintos:

```c
#define OPCODE_KM_MS_READ        0x0501
#define OPCODE_KM_MS_READ_RSP    0x0502
#define OPCODE_KM_MS_WRITE       0x0503
```

Estructuras idénticas a `t_ms_leer`, `t_ms_leer_respuesta`, `t_ms_escribir`.

---

### 3.7 Kernel Memory ↔ SWAP

Canal: conexión directa SWAP → KM (SWAP es cliente, KM es servidor).

#### 3.7.1 Escritura de Bloque

```c
#define OPCODE_SWAP_WRITE        0x0601

typedef struct {
    uint32_t numero_bloque;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes (debe coincidir con block_size)
} __attribute__((packed)) t_swap_escribir;
```

#### 3.7.2 Lectura de Bloque

```c
#define OPCODE_SWAP_READ         0x0602

typedef struct {
    uint32_t numero_bloque;
} __attribute__((packed)) t_swap_leer;
```

**Respuesta (SWAP → KM):**
```c
#define OPCODE_SWAP_READ_RSP     0x0603

typedef struct {
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes (block_size)
} __attribute__((packed)) t_swap_leer_respuesta;
```

---

### 3.8 Kernel Scheduler ↔ IO

Canal: conexión directa IO → KS (IO es cliente, KS es servidor).

#### 3.8.1 STDIN

```c
#define OPCODE_IO_STDIN          0x0701

typedef struct {
    uint32_t pid;
    uint32_t tamanio_a_leer;
} __attribute__((packed)) t_io_stdin;
```

**Respuesta (IO → KS):**
```c
#define OPCODE_IO_STDIN_RSP      0x0702

typedef struct {
    uint32_t tamanio_leido;
    uint8_t  datos[]; // tamanio_leido bytes
} __attribute__((packed)) t_io_stdin_respuesta;
```

#### 3.8.2 STDOUT

```c
#define OPCODE_IO_STDOUT         0x0703

typedef struct {
    uint32_t pid;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_io_stdout;
```

**Respuesta (IO → KS):** `OPCODE_ACK`

#### 3.8.3 SLEEP

```c
#define OPCODE_IO_SLEEP          0x0704

typedef struct {
    uint32_t pid;
    uint32_t tiempo_ms;
} __attribute__((packed)) t_io_sleep;
```

**Respuesta (IO → KS):** `OPCODE_ACK`

---

### 3.9 Syscalls (CPU → Kernel Scheduler)

Cuando la CPU encuentra una instrucción de tipo syscall, envía `OPCODE_PROCESS_RETURNED` con motivo `"SYSCALL"` seguido inmediatamente del mensaje de syscall correspondiente.

#### 3.9.1 MUTEX_CREATE

```c
#define OPCODE_SYSCALL_MUTEX_CREATE  0x0801

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[]; // nombre_length bytes
} __attribute__((packed)) t_syscall_mutex_create;
```

#### 3.9.2 MUTEX_LOCK

```c
#define OPCODE_SYSCALL_MUTEX_LOCK    0x0802

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[];
} __attribute__((packed)) t_syscall_mutex_lock;
```

#### 3.9.3 MUTEX_UNLOCK

```c
#define OPCODE_SYSCALL_MUTEX_UNLOCK  0x0803

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[];
} __attribute__((packed)) t_syscall_mutex_unlock;
```

#### 3.9.4 MEM_ALLOC

```c
#define OPCODE_SYSCALL_MEM_ALLOC     0x0804

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_mem_alloc;
```

#### 3.9.5 MEM_FREE

```c
#define OPCODE_SYSCALL_MEM_FREE      0x0805

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
} __attribute__((packed)) t_syscall_mem_free;
```

#### 3.9.6 SLEEP (syscall)

```c
#define OPCODE_SYSCALL_SLEEP         0x0806

typedef struct {
    uint32_t pid;
    uint32_t tiempo_ms;
} __attribute__((packed)) t_syscall_sleep;
```

#### 3.9.7 STDOUT (syscall)

La CPU extrae el valor de los registros indicados y envía la dirección lógica y tamaño ya resueltos.

```c
#define OPCODE_SYSCALL_STDOUT        0x0807

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_stdout;
```

#### 3.9.8 STDIN (syscall)

```c
#define OPCODE_SYSCALL_STDIN         0x0808

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_stdin;
```

#### 3.9.9 INIT_PROC

```c
#define OPCODE_SYSCALL_INIT_PROC     0x0809

typedef struct {
    uint32_t pid_hijo;
    uint32_t prioridad;
    uint32_t path_length;
    char     path[]; // path_length bytes
} __attribute__((packed)) t_syscall_init_proc;
```

**Nota:** `pid_hijo` es el nuevo PID que asigna el Kernel Scheduler al crear el proceso hijo.

#### 3.9.10 EXIT

```c
#define OPCODE_SYSCALL_EXIT          0x080A

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_syscall_exit;
```

---

## 4. Flujos de Comunicación

### 4.1 Inicio del Sistema

```
KM: Servidor iniciado (puerto N)

KS:   conecta a KM
KS → KM: OPCODE_HANDSHAKE_KS
KM → KS: OPCODE_ACK

MS:   conecta a KM
MS → KM: OPCODE_HANDSHAKE_MS (tamanio, puerto_cpus)
KM → MS: OPCODE_ACK
KM → KS: OPCODE_NEW_MS_AVAILABLE   (notifica que hay más memoria)

SWAP: conecta a KM
SWAP → KM: OPCODE_HANDSHAKE_SWAP (block_size, swap_size)
KM → SWAP: OPCODE_ACK

CPU:  conecta a KS
CPU → KS: OPCODE_HANDSHAKE_CPU_KS (cpu_id)
KS → CPU: OPCODE_ACK

CPU:  conecta a KM
CPU → KM: OPCODE_HANDSHAKE_CPU_KM (cpu_id)
KM → CPU: OPCODE_ACK

KM → CPU: OPCODE_NEW_MS_INFO (ip, puerto)  ← por cada MS conectado
CPU:  conecta a cada MS
CPU → MS: OPCODE_HANDSHAKE_CPU_MS (cpu_id)
MS → CPU: OPCODE_ACK

IO_SLEEP:  conecta a KS
IO_SLEEP → KS: OPCODE_HANDSHAKE_IO ("SLEEP")
KS → IO_SLEEP: OPCODE_ACK

... (igual para STDIN, STDOUT)
```

### 4.2 Creación de Proceso

```
Proceso actual ejecuta INIT_PROC "proceso2" 3

CPU → KS: OPCODE_PROCESS_RETURNED (pid=1, motivo="SYSCALL")
CPU → KS: OPCODE_SYSCALL_INIT_PROC (pid_hijo=2, prioridad=3, path="proceso2")

KS:   asigna PID=2, crea estructura, estado NEW → READY
KS → KM: OPCODE_CREATE_PROCESS (pid=2, prioridad=3, path="proceso2")
KM:   carga instrucciones, inicializa contexto en 0
KM → KS: OPCODE_ACK
KS:   agrega PID=2 a cola de READY
KS → CPU: OPCODE_EXECUTE_PROCESS (pid=2)
```

### 4.3 Ciclo de Instrucción

```
KS → CPU: OPCODE_EXECUTE_PROCESS (pid=5)

CPU → KM: OPCODE_GET_CONTEXT (pid=5)
KM → CPU: OPCODE_CONTEXT_RSP (registros)

loop:
    CPU → KM: OPCODE_FETCH_INSTRUCTION (pid=5, pc)
    KM → CPU: OPCODE_INSTRUCTION_RSP ("SET AX 6")

    CPU: Decodifica y ejecuta

    if syscall:
        CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="SYSCALL")
        CPU → KS: OPCODE_SYSCALL_<...> (según corresponda)
        break

    if interrupt_recibida:
        CPU → KM: OPCODE_SAVE_CONTEXT (pid=5, registros)
        CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="INTERRUPT_...")
        break

    if EXIT:
        CPU → KM: OPCODE_SAVE_CONTEXT (pid=5, registros)
        CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="EXIT")
        break

    if SEG_FAULT:
        CPU → KM: OPCODE_SAVE_CONTEXT (pid=5, registros)
        CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="SEG_FAULT")
        break

    pc++
```

### 4.4 Operación de IO (STDOUT como ejemplo)

```
CPU: ejecuta STDOUT (registro_dir=AX=0x100, registro_tam=BX=24)

CPU → KM: OPCODE_SAVE_CONTEXT (registros actualizados)
CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="SYSCALL")
CPU → KS: OPCODE_SYSCALL_STDOUT (pid=5, dir_log=0x100, tam=24)

KS:   cambia PID=5 a BLOCK
KS:   busca CPU libre o encola
KS → KM: OPCODE_READ_MEMORY (pid=5, dir_log=0x100, tam=24)
KM:   traduce dir_log → dir_fis, lee de MS
KM → KS: OPCODE_READ_MEMORY_RSP (datos="Hola mundo")

KS → IO_STDOUT: OPCODE_IO_STDOUT (pid=5, datos="Hola mundo")
IO_STDOUT: imprime "Hola mundo"
IO_STDOUT → KS: OPCODE_ACK

KS:   cambia PID=5 a READY
KS → CPU: OPCODE_EXECUTE_PROCESS (pid=5)  ← si hay CPU libre/otra
```

### 4.5 Compactación

```
CPU:   ejecuta MEM_ALLOC y KM detecta que necesita compactar

CPU → KS: OPCODE_SYSCALL_MEM_ALLOC (pid=5, segment_id=3, tam=128)
KS → KM: OPCODE_CREATE_SEGMENT (pid=5, segment_id=3, tam=128)
KM:   no hay un solo hueco contiguo suficiente

KM → KS: OPCODE_COMPACT_REQUIRED (pid=5, segment_id=3, tam=128)

KS:   detiene planificación
KS → CPU1: OPCODE_INTERRUPT (tipo=INTERRUPT_COMPACTATION)
KS → CPU2: OPCODE_INTERRUPT (tipo=INTERRUPT_COMPACTATION)

CPU1 → KM: OPCODE_SAVE_CONTEXT
CPU1 → KS: OPCODE_PROCESS_RETURNED (motivo="INTERRUPT_COMPACTATION")
CPU2 → KM: OPCODE_SAVE_CONTEXT
CPU2 → KS: OPCODE_PROCESS_RETURNED (motivo="INTERRUPT_COMPACTATION")

KS → KM: OPCODE_COMPACT_ACK
KM:   compacta memoria (reordena segmentos, actualiza tablas)
KM → KS: OPCODE_COMPACT_FINISHED

KS:   re-planifica procesos desalojados (van al principio de READY)
```

### 4.6 Suspensión y Des-suspensión

```
KS:   detecta que PID=7 superó SUSPENSION_TIMEOUT en BLOCK
KS:   cambia PID=7 de BLOCK a SUSP. BLOCK

KS → KM: OPCODE_SUSPEND_PROCESS (pid=7)
KM:   por cada segmento de PID=7:
    KM → SWAP: OPCODE_SWAP_WRITE (bloque=N, datos=segmento)
    SWAP → KM: OPCODE_ACK
    KM:   libera el segmento de MS
KM → KS: OPCODE_ACK

... tiempo después ...

KM:   detecta que hay espacio libre (por compactación o nuevo MS)
KM → KS: OPCODE_NEW_MS_AVAILABLE (o se dispara internamente en KS)

KS:   recorre susp. ready por prioridad
KS → KM: OPCODE_UNSUSPEND_PROCESS (pid=7)
KM:   asigna nuevos segmentos, restaura desde SWAP
    KM → SWAP: OPCODE_SWAP_READ (bloque=N)
    SWAP → KM: OPCODE_SWAP_READ_RSP (datos)
KM → KS: OPCODE_UNSUSPEND_RESULT (exito=1)

KS:   cambia PID=7 de SUSP. READY a READY
```

---

## 5. Resumen de Opcodes

| Código | Nombre | Origen → Destino | Descripción |
|--------|--------|-----------------|-------------|
| `0x0001` | `HANDSHAKE_KS` | KS → KM | Identificación del Scheduler |
| `0x0002` | `HANDSHAKE_CPU_KM` | CPU → KM | Identificación de CPU ante KM |
| `0x0003` | `HANDSHAKE_CPU_KS` | CPU → KS | Identificación de CPU ante KS |
| `0x0004` | `HANDSHAKE_IO` | IO → KS | Identificación de IO |
| `0x0005` | `HANDSHAKE_MS` | MS → KM | Identificación de Memory Stick |
| `0x0006` | `HANDSHAKE_SWAP` | SWAP → KM | Identificación de SWAP |
| `0x00FF` | `ACK` | — | Confirmación genérica |
| `0x0101` | `CREATE_PROCESS` | KS → KM | Crear proceso |
| `0x0102` | `CREATE_SEGMENT` | KS → KM | Crear segmento |
| `0x0103` | `DELETE_SEGMENT` | KS → KM | Eliminar segmento |
| `0x0104` | `SUSPEND_PROCESS` | KS → KM | Suspender proceso |
| `0x0105` | `UNSUSPEND_PROCESS` | KS → KM | Des-suspender proceso |
| `0x0106` | `UNSUSPEND_RESULT` | KM → KS | Resultado de des-suspensión |
| `0x0107` | `FINISH_PROCESS` | KS → KM | Finalizar proceso |
| `0x0108` | `READ_MEMORY` | KS → KM | Leer datos de memoria |
| `0x0109` | `READ_MEMORY_RSP` | KM → KS | Respuesta con datos leídos |
| `0x010A` | `WRITE_MEMORY` | KS → KM | Escribir datos en memoria |
| `0x010B` | `COMPACT_REQUIRED` | KM → KS | Solicitud de compactación |
| `0x010C` | `COMPACT_ACK` | KS → KM | Confirmación de desalojo |
| `0x010D` | `COMPACT_FINISHED` | KM → KS | Compactación completada |
| `0x010E` | `MEMORY_CORRUPTED` | KM → KS | Memoria corrupta → BSOD |
| `0x010F` | `NEW_MS_AVAILABLE` | KM → KS | Nuevo Memory Stick conectado |
| `0x0201` | `EXECUTE_PROCESS` | KS → CPU | Asignar PID a ejecutar |
| `0x0202` | `INTERRUPT` | KS → CPU | Enviar interrupción |
| `0x0203` | `PROCESS_RETURNED` | CPU → KS | Devolver PID con motivo |
| `0x0301` | `FETCH_INSTRUCTION` | CPU → KM | Pedir instrucción |
| `0x0302` | `INSTRUCTION_RSP` | KM → CPU | Respuesta con instrucción |
| `0x0303` | `GET_CONTEXT` | CPU → KM | Pedir contexto de ejecución |
| `0x0304` | `CONTEXT_RSP` | KM → CPU | Contexto (registros) |
| `0x0305` | `SAVE_CONTEXT` | CPU → KM | Guardar contexto actualizado |
| `0x0401` | `MS_READ` | CPU → MS | Leer de Memory Stick |
| `0x0402` | `MS_READ_RSP` | MS → CPU | Datos leídos |
| `0x0403` | `MS_WRITE` | CPU → MS | Escribir en Memory Stick |
| `0x0501` | `KM_MS_READ` | KM → MS | Leer de Memory Stick (KM) |
| `0x0502` | `KM_MS_READ_RSP` | MS → KM | Datos leídos (KM) |
| `0x0503` | `KM_MS_WRITE` | KM → MS | Escribir en Memory Stick (KM) |
| `0x0601` | `SWAP_WRITE` | KM → SWAP | Escribir bloque en SWAP |
| `0x0602` | `SWAP_READ` | KM → SWAP | Leer bloque de SWAP |
| `0x0603` | `SWAP_READ_RSP` | SWAP → KM | Datos del bloque leído |
| `0x0701` | `IO_STDIN` | KS → IO | Solicitar entrada por teclado |
| `0x0702` | `IO_STDIN_RSP` | IO → KS | Caracteres ingresados |
| `0x0703` | `IO_STDOUT` | KS → IO | Imprimir por pantalla |
| `0x0704` | `IO_SLEEP` | KS → IO | Dormir por N ms |
| `0x0801` | `SYSCALL_MUTEX_CREATE` | CPU → KS | Syscall: crear mutex |
| `0x0802` | `SYSCALL_MUTEX_LOCK` | CPU → KS | Syscall: lock mutex |
| `0x0803` | `SYSCALL_MUTEX_UNLOCK` | CPU → KS | Syscall: unlock mutex |
| `0x0804` | `SYSCALL_MEM_ALLOC` | CPU → KS | Syscall: asignar segmento |
| `0x0805` | `SYSCALL_MEM_FREE` | CPU → KS | Syscall: liberar segmento |
| `0x0806` | `SYSCALL_SLEEP` | CPU → KS | Syscall: sleep |
| `0x0807` | `SYSCALL_STDOUT` | CPU → KS | Syscall: escribir salida |
| `0x0808` | `SYSCALL_STDIN` | CPU → KS | Syscall: leer entrada |
| `0x0809` | `SYSCALL_INIT_PROC` | CPU → KS | Syscall: crear proceso |
| `0x080A` | `SYSCALL_EXIT` | CPU → KS | Syscall: finalizar proceso |
| `0x0901` | `NEW_MS_INFO` | KM → CPU | Notificar nuevo Memory Stick |

---

## 6. Consideraciones de Implementación

### 6.1 Serialización/Deserialización

Se recomienda implementar funciones `serializar_*` y `deserializar_*` por cada mensaje:

```c
// Ejemplo para CREATE_SEGMENT
t_buffer* serializar_crear_segmento(t_crear_segmento* msg) {
    t_buffer* buffer = buffer_create(sizeof(t_header) + sizeof(t_crear_segmento));
    t_header header = { .opcode = OPCODE_CREATE_SEGMENT,
                        .payload_size = sizeof(t_crear_segmento) };
    buffer_add(buffer, &header, sizeof(t_header));
    buffer_add(buffer, msg, sizeof(t_crear_segmento));
    return buffer;
}

t_crear_segmento* deserializar_crear_segmento(void* payload) {
    return (t_crear_segmento*)payload;
}
```

### 6.2 Manejo de Múltiples Clientes

Los servidores (Kernel Scheduler, Kernel Memory, Memory Stick) deben ser multihilo: un hilo principal acepta conexiones y por cada nueva conexión se crea un hilo (o se asigna a un hilo de un pool) para atender los mensajes entrantes.

### 6.3 Descubrimiento de Memory Sticks por las CPUs

Estrategia propuesta: Kernel Memory mantiene una lista de los MS conectados. Al conectarse un nuevo MS, KM envía `OPCODE_NEW_MS_INFO` a todas las CPUs conectadas. Cada CPU establece entonces una nueva conexión TCP al MS indicado.

### 6.4 Sincronización y Atomicidad

- Cada conexión es manejada por un hilo independiente.
- Las estructuras compartidas (colas de planificación, tabla de segmentos) deben protegerse con mutex.
- El envío y recepción por socket debe considerar que `send()` y `recv()` pueden enviar/recibir parcialmente; se debe iterar hasta completar los bytes esperados.

### 6.5 Cierre de Conexiones

Al detectar un `recv()` que retorna 0 (desconexión del peer), el hilo debe:
1. Liberar los recursos asociados a ese cliente
2. Para un Memory Stick: notificar a KS con `OPCODE_MEMORY_CORRUPTED`
3. Para una CPU: marcarla como desconectada, desalojar su proceso si corresponde
4. Cerrar el socket y finalizar el hilo
