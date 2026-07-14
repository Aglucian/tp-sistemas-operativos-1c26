# Mensajes — CPU ↔ Memory Stick

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).
> Handshake definido en [`Mensajes-Handshake.md`](Mensajes-Handshake.md).

**Canal:** CPU → MS (CPU es cliente, MS es servidor). Una conexión por cada Memory Stick.

**Descubrimiento:** Kernel Memory notifica a las CPUs cuando un nuevo Memory Stick se conecta (ver [`Mensajes-KM-MS.md`](Mensajes-KM-MS.md)). La CPU establece entonces una nueva conexión TCP al MS.

---

## 1. Nuevo Memory Stick — Notificación (KM → CPU)

```c
#define OPCODE_NEW_MS_INFO       0x0901

typedef struct {
    uint32_t ip_length;
    uint32_t puerto;
    char     ip[]; // ip_length bytes
} __attribute__((packed)) t_nuevo_ms_info;
```

La CPU recibe este mensaje a través de su conexión con Kernel Memory. Luego inicia una conexión TCP separada al Memory Stick.

---

## 2. Lectura de Datos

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

---

## 3. Escritura de Datos

```c
#define OPCODE_MS_WRITE          0x0403

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_ms_escribir;
```

**Respuesta (MS → CPU):** `OPCODE_ACK`
