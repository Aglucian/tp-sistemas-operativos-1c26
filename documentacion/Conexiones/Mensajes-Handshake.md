# Handshake — Identificación de Módulos

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).

Cada módulo, al establecer la conexión TCP, se identifica enviando un mensaje de handshake. El servidor responde con `OPCODE_ACK` (payload vacío).

---

## 1. Kernel Scheduler → Kernel Memory

```c
#define OPCODE_HANDSHAKE_KS      0x0001
// Payload: vacío (solo header)
```

**Canal:** KS es cliente, KM es servidor.

**Flujo:** KS conecta a KM y envía `OPCODE_HANDSHAKE_KS`. KM responde `OPCODE_ACK`.

---

## 2. CPU → Kernel Memory

```c
#define OPCODE_HANDSHAKE_CPU_KM  0x0002
#define MAX_CPU_ID_LEN           32

typedef struct {
    char cpu_id[MAX_CPU_ID_LEN];
} __attribute__((packed)) t_cpu_identificacion;
```

**Canal:** CPU es cliente, KM es servidor.

---

## 3. CPU → Kernel Scheduler

```c
#define OPCODE_HANDSHAKE_CPU_KS  0x0003

typedef struct {
    char cpu_id[MAX_CPU_ID_LEN];
} __attribute__((packed)) t_cpu_identificacion;
```

**Canal:** CPU es cliente, KS es servidor.

---

## 4. IO → Kernel Scheduler

```c
#define OPCODE_HANDSHAKE_IO      0x0004
#define MAX_IO_TYPE_LEN          16

typedef struct {
    char tipo[MAX_IO_TYPE_LEN]; // "STDIN", "STDOUT" o "SLEEP"
} __attribute__((packed)) t_io_identificacion;
```

**Canal:** IO es cliente, KS es servidor.

---

## 5. Memory Stick → Kernel Memory

```c
#define OPCODE_HANDSHAKE_MS      0x0005

typedef struct {
    uint32_t tamanio_bytes;
    uint32_t puerto_cpus;        // Puerto donde escucha a las CPUs
} __attribute__((packed)) t_ms_identificacion;
```

**Canal:** MS es cliente, KM es servidor.

**Nota:** `puerto_cpus` es el puerto en el que el Memory Stick crea su servidor para que las CPUs conecten y hagan lecturas/escrituras directas. KM reenvía esta información a las CPUs mediante `OPCODE_NEW_MS_INFO`.

---

## 6. SWAP → Kernel Memory

```c
#define OPCODE_HANDSHAKE_SWAP    0x0006

typedef struct {
    uint32_t block_size;
    uint32_t swap_size;
} __attribute__((packed)) t_swap_identificacion;
```

**Canal:** SWAP es cliente, KM es servidor.

---

## 7. ACK

```c
#define OPCODE_ACK               0x00FF
// Payload: vacío
```

Respuesta genérica de confirmación para cualquier operación exitosa.
