# Mensajes — Kernel Memory ↔ SWAP

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).
> Handshake definido en [`Mensajes-Handshake.md`](Mensajes-Handshake.md).

**Canal:** SWAP → KM (SWAP es cliente, KM es servidor). KM reutiliza el mismo socket para enviar comandos de lectura/escritura.

---

## 1. Escritura de Bloque

```c
#define OPCODE_SWAP_WRITE        0x0601

typedef struct {
    uint32_t numero_bloque;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes (debe coincidir con block_size)
} __attribute__((packed)) t_swap_escribir;
```

**Respuesta (SWAP → KM):** `OPCODE_ACK`

---

## 2. Lectura de Bloque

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

## 3. Uso durante Suspensión

Al suspender un proceso, Kernel Memory recorre sus segmentos y por cada uno:

1. Escribe el segmento en un bloque libre de SWAP (`OPCODE_SWAP_WRITE`)
2. Libera el espacio ocupado en el Memory Stick correspondiente

Al des-suspender, por cada segmento:

1. Lee el bloque de SWAP (`OPCODE_SWAP_READ`)
2. Asigna un nuevo segmento en memoria y copia los datos
