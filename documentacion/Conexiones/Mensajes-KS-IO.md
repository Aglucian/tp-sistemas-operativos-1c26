# Mensajes — Kernel Scheduler ↔ IO

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).
> Handshake definido en [`Mensajes-Handshake.md`](Mensajes-Handshake.md).

**Canal:** IO → KS (IO es cliente, KS es servidor). Una conexión persistente por módulo IO.

---

## 1. STDIN

**KS → IO:**

```c
#define OPCODE_IO_STDIN          0x0701

typedef struct {
    uint32_t pid;
    uint32_t tamanio_a_leer;
} __attribute__((packed)) t_io_stdin;
```

IO_STDIN solicita al usuario ingresar `tamanio_a_leer` caracteres por teclado. Espera Enter, trunca o completa con `\0` según corresponda.

**Respuesta (IO → KS):**

```c
#define OPCODE_IO_STDIN_RSP      0x0702

typedef struct {
    uint32_t tamanio_leido;
    uint8_t  datos[]; // tamanio_leido bytes
} __attribute__((packed)) t_io_stdin_respuesta;
```

---

## 2. STDOUT

**KS → IO:**

```c
#define OPCODE_IO_STDOUT         0x0703

typedef struct {
    uint32_t pid;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_io_stdout;
```

IO_STDOUT imprime `datos` por pantalla y en su archivo de log.

**Respuesta (IO → KS):** `OPCODE_ACK`

---

## 3. SLEEP

**KS → IO:**

```c
#define OPCODE_IO_SLEEP          0x0704

typedef struct {
    uint32_t pid;
    uint32_t tiempo_ms;
} __attribute__((packed)) t_io_sleep;
```

IO_SLEEP ejecuta `usleep(tiempo_ms * 1000)` antes de responder.

**Respuesta (IO → KS):** `OPCODE_ACK`
