# Mensajes — Kernel Scheduler ↔ CPU

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).
> Handshake definido en [`Mensajes-Handshake.md`](Mensajes-Handshake.md).

**Canal:** CPU → KS (CPU es cliente, KS es servidor). Una conexión persistente por CPU, bidireccional.

---

## 1. Ejecutar Proceso (KS → CPU)

```c
#define OPCODE_EXECUTE_PROCESS   0x0201

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_ejecutar_proceso;
```

KS envía este mensaje cuando asigna un proceso a la CPU. La CPU debe obtener el contexto desde Kernel Memory y comenzar el ciclo de instrucción.

---

## 2. Interrupción (KS → CPU)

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

| Tipo | Significado |
|------|-------------|
| `INTERRUPT_QUANTUM` | Fin de quantum (RR). CPU guarda contexto y devuelve el PID. |
| `INTERRUPT_PREEMPTION` | Llegó un proceso de mayor prioridad (colas multinivel). |
| `INTERRUPT_COMPACTATION` | Kernel Memory necesita compactar. CPU debe desalojar. |

---

## 3. Proceso Devuelto (CPU → KS)

```c
#define OPCODE_PROCESS_RETURNED  0x0203
#define MAX_MOTIVO_LEN           32

typedef struct {
    uint32_t pid;
    char     motivo[MAX_MOTIVO_LEN];
} __attribute__((packed)) t_proceso_devuelto;
```

Valores posibles de `motivo`:

| Motivo | Significado |
|--------|-------------|
| `"EXIT"` | El proceso ejecutó la syscall EXIT |
| `"SEG_FAULT"` | Segmentation fault (acceso fuera de límites) |
| `"INTERRUPT_QUANTUM"` | Desalojado por fin de quantum |
| `"INTERRUPT_PREEMPTION"` | Desalojado por cola más prioritaria |
| `"INTERRUPT_COMPACTATION"` | Desalojado por compactación |
| `"SYSCALL"` | El proceso ejecutó una syscall. A continuación viene el opcode de la syscall (ver [`Mensajes-Syscalls.md`](Mensajes-Syscalls.md)) |

**Nota:** Cuando el motivo es `"SYSCALL"`, inmediatamente después de este mensaje la CPU envía el mensaje de syscall correspondiente (ej: `OPCODE_SYSCALL_MUTEX_LOCK`, etc.), usando el mismo socket.

---

## 4. Sin Proceso Disponible (KS → CPU)

```c
#define OPCODE_WAIT_PROCESS      0x0204
// Payload: vacío
```

KS envía esto cuando no hay ningún proceso listo para ejecutar. La CPU debe esperar hasta recibir un `OPCODE_EXECUTE_PROCESS`.
