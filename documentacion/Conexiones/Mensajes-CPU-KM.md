# Mensajes — CPU ↔ Kernel Memory

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).
> Handshake definido en [`Mensajes-Handshake.md`](Mensajes-Handshake.md).

**Canal:** CPU → KM (CPU es cliente, KM es servidor). Una conexión persistente por CPU.

---

## 1. Obtener Instrucción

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
    char     instruccion[]; // longitud bytes, null-terminada
} __attribute__((packed)) t_instruccion_respuesta;
```

La instrucción se devuelve como string (ej: `"SET AX 6"`, `"SUM AX BX"`, `"EXIT"`).

---

## 2. Obtener Contexto de Ejecución

Se envía cuando el Kernel Scheduler asigna un PID a la CPU.

```c
#define OPCODE_GET_CONTEXT       0x0303

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_obtener_contexto;
```

**Respuesta (KM → CPU) — Registros de la CPU:**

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

**Nota:** La tabla de segmentos se mantiene únicamente en Kernel Memory. La CPU traduce direcciones lógicas a físicas usando `SEGMENT_MAX_SIZE` (de su configuración).

---

## 3. Guardar Contexto de Ejecución

Se envía antes de devolver un proceso al Kernel Scheduler (por interrupción, syscall o finalización).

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

**Respuesta (KM → CPU):** `OPCODE_ACK`
