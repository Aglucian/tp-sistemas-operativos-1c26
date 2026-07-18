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

---

## 4. Obtener Tabla de Segmentos

Se envía cuando la CPU necesita traducir direcciones lógicas a físicas (para ejecutar `MOV_IN`/`MOV_OUT`/`COPY_MEM`). La CPU cachea la tabla localmente para todo el ciclo de ejecución del proceso.

```c
#define OPCODE_SEGMENT_TABLE      0x0306

typedef struct {
    uint32_t segment_id;
    uint32_t base;        // Dirección física base del segmento
    uint32_t tamanio;     // Tamaño del segmento en bytes
} __attribute__((packed)) t_segmento;

typedef struct {
    uint32_t pid;
    uint32_t cantidad;    // Número de segmentos
    t_segmento segmentos[];  // `cantidad` entradas (flexible array)
} __attribute__((packed)) t_segment_table;
```

**Protocolo**:
1. CPU → KM: `OPCODE_SEGMENT_TABLE` + `uint32_t pid`.
2. KM → CPU: `OPCODE_SEGMENT_TABLE` + `t_segment_table` con la tabla del PID.
3. Si el PID no existe o no tiene segmentos, KM responde con `t_segment_table{cantidad=0}`.

**Traducción en la CPU**:

```c
num_segmento    = dir_logica / SEGMENT_MAX_SIZE;
desplazamiento  = dir_logica % SEGMENT_MAX_SIZE;
dir_fisica      = tabla[num_segmento].base + desplazamiento;
```

**Validación de bounds**: la CPU debe verificar que `desplazamiento + tam_bloque <= tabla[num_segmento].tamanio` antes de cada read/write. Si no, devuelve el proceso al KS con motivo `"SEG_FAULT"`.

**Nota sobre cache**: la CPU cachea la tabla durante toda la ejecución del proceso. Si KM modifica la tabla mid-execution (e.g., compactación), la CPU no se entera. KM debe avisar a la CPU con `OPCODE_INTERRUPT{tipo=COMPACTATION}` antes de modificar.

---

## 5. Configuración compartida: `SEGMENT_MAX_SIZE`

Tanto la CPU como KM deben usar el mismo valor de `SEGMENT_MAX_SIZE` para que la traducción de direcciones lógicas a físicas sea consistente. Las pruebas preliminares del TP fijan este valor en **128** (en `cpu.config` y `kernel_memory.config`). Si un módulo usa 128 y el otro 256, las direcciones lógicas se traducirán a segmentos distintos y se producirán SEG_FAULT incorrectos.

**Cómo se usa en la CPU**:
- `num_segmento = dir_logica / SEGMENT_MAX_SIZE`
- `desplazamiento = dir_logica % SEGMENT_MAX_SIZE`
- La tabla de segmentos tiene `cantidad_segmentos` entradas, indexadas por `num_segmento`.
- Si `num_segmento >= cantidad_segmentos`, SEG_FAULT.
