# Módulo I/O — Funcionamiento y Estado

> Documentación técnica del módulo I/O. Describe la implementación actual, su interacción con los demás módulos y lo que falta para completarlo.

---

## 1. Funcionamiento interno

### 1.1 Inicialización (`main.c`)

El módulo I/O es un **cliente** de Kernel Scheduler. Se conecta via TCP y permanece en un loop de atención recibiendo pedidos.

**Uso:**
```bash
./bin/io <STDIN|STDOUT|SLEEP> [archivo_config]
```

**Parámetros:**
- `argv[1]` (obligatorio): tipo de I/O (`STDIN`, `STDOUT` o `SLEEP`)
- `argv[2]` (opcional): path al archivo de config (default: `io.config`)

**Secuencia de inicialización:**
1. Registrar handlers de señales (SIGINT, SIGTERM)
2. Crear logger (`tp_requiemSO.log`, módulo `log_IO`)
3. Leer config (`KERNEL_SCHEDULER_IP`, `KERNEL_SCHEDULER_PUERTO`)
4. Conectar a KS como cliente (`crear_conexion`)
5. Handshake: enviar `OP_HANDSHAKE_IO` con `{tipo}` y esperar `OPCODE_ACK`
6. Entrar en loop de atención

### 1.2 Bucle principal

```c
while (keep_running) {
    recibir_mensaje(socket_ks, &opcode, &payload, &payload_size);
    switch (opcode) {
        case OPCODE_IO_STDIN:  io_atender_stdin(socket); break;
        case OPCODE_IO_STDOUT: io_atender_stdout(socket); break;
        case OPCODE_IO_SLEEP:  io_atender_sleep(socket); break;
    }
}
```

### 1.3 Tipos de I/O soportados

| Tipo | Opcode recibido | Respuesta | Timeout |
|------|---------------|-----------|---------|
| **STDOUT** | `OPCODE_IO_STDOUT` (0x0703) | `OPCODE_ACK` | N/A |
| **STDIN** | `OPCODE_IO_STDIN` (0x0701) | `OPCODE_IO_STDIN_RSP` (0x0702) | 5 segundos |
| **SLEEP** | `OPCODE_IO_SLEEP` (0x0704) | `OPCODE_ACK` | N/A |

### 1.4 Estructura de configuración

```c
typedef struct {
    char* ip_kernel_scheduler;
    char* puerto_kernel_scheduler;
    char* log_level;
} t_config_io;
```

### 1.5 Configuración

Archivo: `io/src/IO.config`
```
LOG_LEVEL=INFO
KERNEL_SCHEDULER_IP=127.0.0.1
KERNEL_SCHEDULER_PUERTO=8004
```

---

## 2. Interacción con los otros módulos

### 2.1 Diagrama de conexiones

```
    [ Kernel Scheduler ]
           (server)
              ▲
              │ TCP client
              │
    +-----------------+
    |      I/O        |
    |   (cliente)     |
    +-----------------+
```

### 2.2 Protocolo KS → I/O

Según `documentacion/Conexiones/Mensajes-KS-IO.md`:

**Handshake:**
| Dirección | Opcode | Payload |
|-----------|--------|---------|
| IO → KS | `OP_HANDSHAKE_IO` (0x0004) | `t_io_identificacion{tipo}` |
| KS → IO | `OPCODE_ACK` (0x00FF) | vacío |

**Operaciones:**

| Opcode | Dirección | Payload | Respuesta |
|--------|-----------|---------|-----------|
| `OPCODE_IO_STDIN` (0x0701) | KS → IO | `t_io_stdin{pid, tamanio_a_leer}` | `OPCODE_IO_STDIN_RSP` con datos |
| `OPCODE_IO_STDOUT` (0x0703) | KS → IO | `t_io_stdout{pid, tamanio, datos[]}` | `OPCODE_ACK` |
| `OPCODE_IO_SLEEP` (0x0704) | KS → IO | `t_io_sleep{pid, tiempo_ms}` | `OPCODE_ACK` |

---

## 3. Implementación de operaciones

### 3.1 STDOUT

```c
void io_atender_stdout(int socket) {
    // 1. Recibir t_io_stdout{pid, tamanio, datos[]}
    // 2. Log: "## (PID) - Inicia IO - Tipo: STDOUT"
    // 3. Imprimir datos por stdout
    // 4. Log: "## (PID) - Fin IO"
    // 5. Enviar OPCODE_ACK
}
```

### 3.2 STDIN

```c
void io_atender_stdin(int socket) {
    // 1. Recibir t_io_stdin{pid, tamanio_a_leer}
    // 2. Log: "## (PID) - Inicia IO - Tipo: STDIN"
    // 3. Mostrar prompt: "Ingrese datos: "
    // 4. Leer con timeout de 5 segundos (select)
    // 5. Enviar t_io_stdin_respuesta{tamanio_leido, datos[]}
    // 6. Log: "## (PID) - Fin IO"
}
```

### 3.3 SLEEP

```c
void io_atender_sleep(int socket) {
    // 1. Recibir t_io_sleep{pid, tiempo_ms}
    // 2. Log: "## (PID) - Inicia IO - Tipo: SLEEP"
    // 3. usleep(tiempo_ms * 1000)
    // 4. Log: "## (PID) - Fin IO"
    // 5. Enviar OPCODE_ACK
}
```

---

## 4. Robustez implementada

| Feature | Estado |
|---------|--------|
| Validación de tipo_io (argv[1]) | ✅ |
| Validación de logger NULL | ✅ |
| Validación de config NULL | ✅ |
| Validación de conexión a KS | ✅ |
| Handshake con KS | ✅ |
| Loop de atención infinito | ✅ |
| Handler de señales (SIGINT/SIGTERM) | ✅ |
| Cleanup: cerrar socket | ✅ |
| Cleanup: destruir config | ✅ |
| Cleanup: destruir logger | ✅ |
| Timeout en STDIN (5 segundos) | ✅ |
| Logs obligatorios (`## (PID) - Inicia/Fin IO`) | ✅ |

---

## 5. Lo que falta

### 5.1 Pendiente de integración

| Item | Descripción | Estado |
|------|-------------|--------|
| KS debe enviar IO_REQUESTs | KS tiene los opcodes pero debe implementarse el envío | ⏳ Pendiente |
| Tests automatizados | No hay tests | ❌ |

### 5.2 Mejoras opcionales

| Item | Prioridad |
|------|-----------|
| Hacer timeout de STDIN configurable | BAJA |
| Redirigir stdin/stdout para testing | BAJA |

---

## 6. Archivos del módulo

```
io/
├── Makefile
├── settings.mk
├── io.config            # KERNEL_SCHEDULER_IP=127.0.0.1, PUERTO=8004
├── src/
│   ├── main.c           # Cliente, loop, dispatch
│   ├── main.h           # t_config_io
│   ├── io_protocol.h    # Opcodes y structs
│   └── io_protocol.c    # Handlers STDIN/STDOUT/SLEEP
├── bin/                 # Binario compilado
└── obj/                 # Objetos intermedios
```

---

## 7. Resumen ejecutivo

| Categoría | Items | Estado |
|-----------|-------|--------|
| Funcionalidad core | 6 | ✅ 6/6 implementados |
| Robustez | 10 | ✅ 10/10 implementados |
| Integración con KS | 1 | ⏳ KS debe enviar requests |
| Testing | 1 | ❌ No implementado |

**El módulo I/O está operativo**: conecta a KS, recibe y procesa pedidos de STDIN/STDOUT/SLEEP, y responde correctamente. Solo resta que KS esté configurado para enviarle pedidos.
