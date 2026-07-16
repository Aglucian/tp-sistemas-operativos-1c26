# Mensajes — Kernel Scheduler ↔ Kernel Memory

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).
> Handshake definido en [`Mensajes-Handshake.md`](Mensajes-Handshake.md).

**Canal:** KS → KM (KS es cliente, KM es servidor). Una sola conexión persistente.

---

## 1. Creación de Proceso

```c
#define OPCODE_CREATE_PROCESS    0x0101

typedef struct {
    uint32_t pid;
    uint32_t prioridad;
    uint32_t path_length;
    char     path[];           // path_length bytes, sin null terminator
} __attribute__((packed)) t_crear_proceso;
```

**Respuesta (KM → KS):** `OPCODE_ACK`

---

## 2. Creación de Segmento

```c
#define OPCODE_CREATE_SEGMENT    0x0102

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_crear_segmento;
```

**Respuesta exitosa:** `OPCODE_ACK`

**Respuesta si requiere compactación:**

```c
#define OPCODE_COMPACT_REQUIRED  0x0109

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_compact_required;
```

---

## 3. Eliminación de Segmento

```c
#define OPCODE_DELETE_SEGMENT    0x0103

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
} __attribute__((packed)) t_eliminar_segmento;
```

---

## 4. Suspensión de Proceso

```c
#define OPCODE_SUSPEND_PROCESS   0x0104

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_suspender_proceso;
```

---

## 5. Des-suspensión de Proceso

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

---

## 6. Finalización de Proceso

```c
#define OPCODE_FINISH_PROCESS    0x0107

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_finalizar_proceso;
```

---

## 7. Lectura de Datos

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

---

## 8. Escritura de Datos

```c
#define OPCODE_WRITE_MEMORY      0x010A

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
    uint8_t  datos[]; // tamanio bytes
} __attribute__((packed)) t_escribir_memoria;
```

---

## 9. Compactación — Solicitud

**KM → KS (notifica que debe compactar):**

```c
#define OPCODE_COMPACT_REQUIRED  0x010B
// Payload: reutiliza t_compact_required
```

**KS → KM (confirma que todas las CPUs desalojaron):**

```c
#define OPCODE_COMPACT_ACK       0x010C
// Payload: vacío
```

**KM → KS (compactación finalizada):**

```c
#define OPCODE_COMPACT_FINISHED  0x010D
// Payload: vacío
```

---

## 10. Memoria Corrupta

```c
#define OPCODE_MEMORY_CORRUPTED  0x010E
// Payload: vacío — KS ejecuta BSOD
```

---

## 11. Nuevo Memory Stick Disponible

```c
#define OPCODE_NEW_MS_AVAILABLE  0x010F
// Payload: vacío — KS intenta des-suspender procesos
```
