# Comunicación entre Módulos — Plug & Pray

## 1. Arquitectura de Red

### 1.1 Topología

```
    +──────────────+       +──────────────+
    │     IO 1     │       │     IO N     │
    │  (cliente)   │       │  (cliente)   │
    +──────┬───────+       +──────┬───────+
           │                      │
           │  TCP client          │  TCP client
           ▼                      ▼
    +──────────────────────────────────────+
    │          Kernel Scheduler            │
    │  ┌────────────┐   ┌──────────────┐   │
    │  │ Serv. CPUs │   │ Serv. IOs    │   │
    │  └─────┬──────┘   └──────────────┘   │
    │  ┌─────┴──────────────────────────┐  │
    │  │  Cliente → Kernel Memory       │  │
    │  └──────────────┬─────────────────┘  │
    +─────────────────┼────────────────────+
                      │
                      │ TCP client
                      ▼
    +──────────────────────────────────────────+
    │             Kernel Memory                 │
    │  ┌─────────────────────────────────────┐  │
    │  │  Servidor multihilo                 │  │
    │  │  • Kernel Scheduler                 │  │
    │  │  • CPUs                             │  │
    │  │  • Memory Sticks                    │  │
    │  │  • SWAP                             │  │
    │  └──┬──────┬──────┬────────┬───────────┘  │
    +─────┼──────┼──────┼────────┼──────────────+
          │      │      │        │
          │      │      │        │
    ┌─────┘      │      │        └──────┐
    │            │      │               │
    ▼            ▼      ▼               ▼
  +──────+   +──────+ +──────+      +──────+
  │ CPU 1│   │CPU N │ │MemStk│      │ SWAP │
  │(cli.)│   │(cli.)│ │(cli.)│      │(cli.)│
  +──────+   +──────+ +──────+      +──────+
     │                  │
     │  TCP client      │  TCP server
     ▼                  ▼
  +─────────────────────────────────────+
  │          Memory Stick               │
  │  ┌─────────────────────────────┐    │
  │  │ • Servidor para CPUs        │    │
  │  │ • Cliente de Kernel Memory  │    │
  │  └─────────────────────────────┘    │
  +─────────────────────────────────────+
```

### 1.2 Roles por Módulo

| Módulo | Conexiones iniciadas (cliente) | Conexiones aceptadas (servidor) |
|--------|-------------------------------|--------------------------------|
| Kernel Scheduler | 1 → Kernel Memory | N CPUs + N IO |
| Kernel Memory | — | Kernel Scheduler + N CPUs + N Memory Stick + SWAP |
| CPU | 1 → Kernel Scheduler, 1 → Kernel Memory, N → Memory Sticks | — |
| Memory Stick | 1 → Kernel Memory | N CPUs |
| IO | 1 → Kernel Scheduler | — |
| SWAP | 1 → Kernel Memory | — |

### 1.3 Puertos

Cada módulo servidor expone un puerto configurable. Los clientes conocen IP y puerto del servidor al que conectarse también por archivo de configuración.

---

## 2. Protocolo General

### 2.1 Header

Toda comunicación utiliza un header de 8 bytes que antecede al payload:

```c
typedef struct {
    uint32_t opcode;
    uint32_t payload_size;
} __attribute__((packed)) t_header;
```

### 2.2 Convenio de Serialización

1. Se calcula el tamaño total: `sizeof(t_header) + payload_size`
2. Se reserva un buffer contiguo con `malloc(total_size)`
3. Se copia el header al inicio del buffer con `memcpy`
4. Se copian los campos del payload uno tras otro con `memcpy`
5. Se envía todo el buffer con un único `send()`
6. El receptor hace `recv()` de 8 bytes (header), luego `recv()` de `payload_size` bytes (cuerpo)

### 2.3 Endianness

Little-endian (nativo de x86). No hay conversión de orden de bytes.

### 2.4 Recepción

Tanto `send()` como `recv()` pueden transferir parcialmente. Se debe iterar hasta completar los bytes esperados.

---

## 3. Índice de Documentos

| Documento | Contenido |
|-----------|-----------|
| [`Mensajes-Handshake.md`](Mensajes-Handshake.md) | Identificación de cada módulo al conectarse (KS, CPU, IO, MS, SWAP) |
| [`Mensajes-KS-KM.md`](Mensajes-KS-KM.md) | Kernel Scheduler ↔ Kernel Memory: procesos, segmentos, compactación, memoria |
| [`Mensajes-KS-CPU.md`](Mensajes-KS-CPU.md) | Kernel Scheduler ↔ CPU: ejecución de proceso, interrupciones |
| [`Mensajes-CPU-KM.md`](Mensajes-CPU-KM.md) | CPU ↔ Kernel Memory: instrucciones, contexto de ejecución |
| [`Mensajes-CPU-MS.md`](Mensajes-CPU-MS.md) | CPU ↔ Memory Stick: lectura/escritura de datos |
| [`Mensajes-KM-MS.md`](Mensajes-KM-MS.md) | Kernel Memory ↔ Memory Stick: lectura/escritura de datos |
| [`Mensajes-KM-SWAP.md`](Mensajes-KM-SWAP.md) | Kernel Memory ↔ SWAP: lectura/escritura de bloques |
| [`Mensajes-KS-IO.md`](Mensajes-KS-IO.md) | Kernel Scheduler ↔ IO: STDIN, STDOUT, SLEEP |
| [`Mensajes-Syscalls.md`](Mensajes-Syscalls.md) | Syscalls: CPU → Kernel Scheduler (mutex, memoria, IO, procesos) |
| [`Flujos.md`](Flujos.md) | Diagramas de secuencia de los flujos típicos del sistema |
| [`Anexo.md`](Anexo.md) | Tabla completa de opcodes y consideraciones de implementación |
