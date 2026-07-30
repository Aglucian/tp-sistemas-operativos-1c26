# Mensajes — Kernel Memory ↔ Memory Stick

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).
> Handshake definido en [`Mensajes-Handshake.md`](Mensajes-Handshake.md).

**Canal:** KM → MS (MS inició la conexión como cliente, pero KM reutiliza el mismo socket para enviar comandos).

---

## 1. Lectura de Datos

```c
#define OPCODE_KM_MS_READ        0x0501

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
} __attribute__((packed)) t_km_ms_leer;
```

**Respuesta (MS → KM):**

```c
#define OPCODE_KM_MS_READ_RSP    0x0502

typedef struct {
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_km_ms_leer_respuesta;
```

---

## 2. Escritura de Datos

```c
#define OPCODE_KM_MS_WRITE       0x0503

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_km_ms_escribir;
```

**Respuesta (MS → KM):** `OPCODE_ACK`

---

## 3. Notificación a CPUs

Cuando un Memory Stick se conecta, Kernel Memory extrae la IP de la conexión entrante y el `puerto_cpus` del handshake, y envía a cada CPU:

```c
#define OPCODE_NEW_MS_INFO       0x0901

typedef struct {
    uint32_t ip_length;
    uint32_t puerto;
    char     ip[];
} __attribute__((packed)) t_nuevo_ms_info;
```

Esto permite que las CPUs establezcan una conexión directa con el nuevo Memory Stick para operaciones de lectura/escritura durante el ciclo de instrucción.
