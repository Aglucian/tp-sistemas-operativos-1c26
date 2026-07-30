# Mensajes — Kernel Memory ↔ SWAP

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).
> Handshake definido en [`Mensajes-Handshake.md`](Mensajes-Handshake.md).

> **Última actualización**: 2026-07-17 — protocolo nuevo implementado en SWAP.

**Canal:** SWAP → KM (SWAP es cliente, KM es servidor). Conexión persistente. KM reutiliza el mismo socket para enviar comandos de SUSPEND/UNSUSPEND/FREE.

---

## 1. Handshake

```c
#define OP_HANDSHAKE_SWAP  0x0006
```

1. SWAP → KM: `OP_HANDSHAKE_SWAP` (sin payload).
2. KM → SWAP: `OP_ACK` (0x00FF).

Si el handshake falla, SWAP aborta.

---

## 2. Suspender Proceso (KM → SWAP)

```c
#define OP_SWAP_SUSPEND  0x0601

typedef struct {
    uint32_t pid;
    uint32_t tamanio;
    uint32_t datos[]; // tamanio bytes
} __attribute__((packed)) t_suspend_request;
```

KM envía este mensaje cuando un proceso pasa a SUSPENDED_BLOCKED. SWAP asigna bloques al pid (First-Fit) y copia los datos.

**Respuesta (SWAP → KM):**

```c
#define OP_SWAP_SUSPEND_ACK  0x0602

typedef struct {
    uint32_t pid;
    uint8_t  exito;  // 1 = ok, 0 = sin espacio
} __attribute__((packed)) t_suspend_ack;
```

Si `exito=0`, KM debe loguear el error y manejar el caso (e.g., rechazar la suspensión).

---

## 3. Dessuspender Proceso (KM → SWAP)

```c
#define OP_SWAP_UNSUSPEND  0x0603

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_unsuspend_request;
```

KM envía este mensaje cuando un proceso suspendido necesita volver a memoria. SWAP lee todos los bloques del pid y concatena los datos.

**Respuesta (SWAP → KM):**

```c
#define OP_SWAP_UNSUSPEND_RESULT  0x0604

typedef struct {
    uint32_t pid;
    uint8_t  exito;     // 1 = ok, 0 = no encontrado
    uint32_t tamanio;
    uint32_t datos[];   // tamanio bytes (solo si exito=1)
} __attribute__((packed)) t_unsuspend_result;
```

---

## 4. Liberar Bloques (KM → SWAP)

```c
#define OP_SWAP_FREE  0x0605

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_free_request;
```

KM envía este mensaje cuando un proceso termina (EXIT) o cuando se compacta. SWAP marca todos los bloques del pid como libres.

**Respuesta (SWAP → KM):**

```c
#define OP_SWAP_FREE_ACK  0x0606

typedef struct {
    uint32_t pid;
    uint8_t  exito;  // 1 = ok (liberó al menos un bloque), 0 = no encontrado
} __attribute__((packed)) t_free_ack;
```

---

## 5. Uso durante Suspensión

Al suspender un proceso:

1. KS detecta que un proceso en BLOCKED excedió `suspension_timeout`.
2. KS → KM: `OPCODE_SUSPEND_PROCESS` (ver `documentacion/Conexiones/Mensajes-KS-KM.md`).
3. KM serializa el estado del proceso (PC, registros, segmentos) y los envía a SWAP:
   - KM → SWAP: `OP_SWAP_SUSPEND(pid, tamanio, datos[])`.
4. SWAP asigna bloques y copia los datos con First-Fit.
5. SWAP → KM: `OP_SWAP_SUSPEND_ACK(pid, exito)`.
6. KM libera los segmentos en MS.
7. KM → KS: ACK.
8. KS cambia estado del proceso a SUSPENDED_BLOCKED.

Al des-suspender:

1. KS → KM: `OPCODE_UNSUSPEND_PROCESS` (ver `documentacion/Conexiones/Mensajes-KS-KM.md`).
2. KM → SWAP: `OP_SWAP_UNSUSPEND(pid)`.
3. SWAP lee todos los bloques del pid y concatena.
4. SWAP → KM: `OP_SWAP_UNSUSPEND_RESULT(pid, exito, tamanio, datos[])`.
5. KM restaura el contexto en MS.
6. KM → KS: ACK.
7. KS cambia estado del proceso a SUSPENDED_READY o BLOCKED.

Al finalizar:

1. KM → SWAP: `OP_SWAP_FREE(pid)`.
2. SWAP marca todos los bloques del pid como libres.
3. SWAP → KM: `OP_SWAP_FREE_ACK(pid, exito)`.
