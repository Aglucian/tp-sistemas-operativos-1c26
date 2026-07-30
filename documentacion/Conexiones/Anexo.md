# Anexo — Resumen de Opcodes y Consideraciones

> Documento de referencia. Consultar los documentos específicos para estructuras detalladas.

---

## 1. Tabla Completa de Opcodes

| Código | Nombre | Origen → Destino | Descripción |
|--------|--------|-----------------|-------------|
| `0x0001` | `HANDSHAKE_KS` | KS → KM | Identificación del Scheduler |
| `0x0002` | `HANDSHAKE_CPU_KM` | CPU → KM | Identificación de CPU ante KM |
| `0x0003` | `HANDSHAKE_CPU_KS` | CPU → KS | Identificación de CPU ante KS |
| `0x0004` | `HANDSHAKE_IO` | IO → KS | Identificación de IO |
| `0x0005` | `HANDSHAKE_MS` | MS → KM | Identificación de Memory Stick |
| `0x0006` | `HANDSHAKE_SWAP` | SWAP → KM | Identificación de SWAP |
| `0x00FF` | `ACK` | — | Confirmación genérica |
| `0x0101` | `CREATE_PROCESS` | KS → KM | Crear proceso |
| `0x0102` | `CREATE_SEGMENT` | KS → KM | Crear segmento |
| `0x0103` | `DELETE_SEGMENT` | KS → KM | Eliminar segmento |
| `0x0104` | `SUSPEND_PROCESS` | KS → KM | Suspender proceso |
| `0x0105` | `UNSUSPEND_PROCESS` | KS → KM | Des-suspender proceso |
| `0x0106` | `UNSUSPEND_RESULT` | KM → KS | Resultado de des-suspensión |
| `0x0107` | `FINISH_PROCESS` | KS → KM | Finalizar proceso |
| `0x0108` | `READ_MEMORY` | KS → KM | Leer datos de memoria |
| `0x0109` | `READ_MEMORY_RSP` | KM → KS | Respuesta con datos leídos |
| `0x010A` | `WRITE_MEMORY` | KS → KM | Escribir datos en memoria |
| `0x010B` | `COMPACT_REQUIRED` | KM → KS | Solicitud de compactación |
| `0x010C` | `COMPACT_ACK` | KS → KM | Confirmación de desalojo |
| `0x010D` | `COMPACT_FINISHED` | KM → KS | Compactación completada |
| `0x010E` | `MEMORY_CORRUPTED` | KM → KS | Memoria corrupta → BSOD |
| `0x010F` | `NEW_MS_AVAILABLE` | KM → KS | Nuevo Memory Stick conectado |
| `0x0201` | `EXECUTE_PROCESS` | KS → CPU | Asignar PID a ejecutar |
| `0x0202` | `INTERRUPT` | KS → CPU | Enviar interrupción |
| `0x0203` | `PROCESS_RETURNED` | CPU → KS | Devolver PID con motivo |
| `0x0204` | `WAIT_PROCESS` | KS → CPU | No hay procesos para ejecutar |
| `0x0301` | `FETCH_INSTRUCTION` | CPU → KM | Pedir instrucción |
| `0x0302` | `INSTRUCTION_RSP` | KM → CPU | Respuesta con instrucción |
| `0x0303` | `GET_CONTEXT` | CPU → KM | Pedir contexto de ejecución |
| `0x0304` | `CONTEXT_RSP` | KM → CPU | Contexto (registros) |
| `0x0305` | `SAVE_CONTEXT` | CPU → KM | Guardar contexto actualizado |
| `0x0401` | `MS_READ` | CPU → MS | Leer de Memory Stick |
| `0x0402` | `MS_READ_RSP` | MS → CPU | Datos leídos |
| `0x0403` | `MS_WRITE` | CPU → MS | Escribir en Memory Stick |
| `0x0501` | `KM_MS_READ` | KM → MS | Leer de Memory Stick (KM) |
| `0x0502` | `KM_MS_READ_RSP` | MS → KM | Datos leídos (KM) |
| `0x0503` | `KM_MS_WRITE` | KM → MS | Escribir en Memory Stick (KM) |
| `0x0601` | `SWAP_WRITE` | KM → SWAP | Escribir bloque en SWAP |
| `0x0602` | `SWAP_READ` | KM → SWAP | Leer bloque de SWAP |
| `0x0603` | `SWAP_READ_RSP` | SWAP → KM | Datos del bloque leído |
| `0x0701` | `IO_STDIN` | KS → IO | Solicitar entrada por teclado |
| `0x0702` | `IO_STDIN_RSP` | IO → KS | Caracteres ingresados |
| `0x0703` | `IO_STDOUT` | KS → IO | Imprimir por pantalla |
| `0x0704` | `IO_SLEEP` | KS → IO | Dormir por N ms |
| `0x0801` | `SYSCALL_MUTEX_CREATE` | CPU → KS | Syscall: crear mutex |
| `0x0802` | `SYSCALL_MUTEX_LOCK` | CPU → KS | Syscall: lock mutex |
| `0x0803` | `SYSCALL_MUTEX_UNLOCK` | CPU → KS | Syscall: unlock mutex |
| `0x0804` | `SYSCALL_MEM_ALLOC` | CPU → KS | Syscall: asignar segmento |
| `0x0805` | `SYSCALL_MEM_FREE` | CPU → KS | Syscall: liberar segmento |
| `0x0806` | `SYSCALL_SLEEP` | CPU → KS | Syscall: sleep |
| `0x0807` | `SYSCALL_STDOUT` | CPU → KS | Syscall: escribir salida |
| `0x0808` | `SYSCALL_STDIN` | CPU → KS | Syscall: leer entrada |
| `0x0809` | `SYSCALL_INIT_PROC` | CPU → KS | Syscall: crear proceso |
| `0x080A` | `SYSCALL_EXIT` | CPU → KS | Syscall: finalizar proceso |
| `0x0901` | `NEW_MS_INFO` | KM → CPU | Notificar nuevo Memory Stick |

---

## 2. Consideraciones de Implementación

### 2.1 Serialización/Deserialización

Se recomienda implementar funciones `serializar_*` y `deserializar_*` por cada mensaje:

```c
// Ejemplo para CREATE_SEGMENT
t_buffer* serializar_crear_segmento(t_crear_segmento* msg) {
    t_buffer* buffer = buffer_create(sizeof(t_header) + sizeof(t_crear_segmento));
    t_header header  = { .opcode = OPCODE_CREATE_SEGMENT,
                         .payload_size = sizeof(t_crear_segmento) };
    buffer_add(buffer, &header, sizeof(t_header));
    buffer_add(buffer, msg, sizeof(t_crear_segmento));
    return buffer;
}

t_crear_segmento* deserializar_crear_segmento(void* payload) {
    return (t_crear_segmento*) payload;
}
```

Para mensajes con campos dinámicos (arrays, strings):

```c
t_buffer* serializar_crear_proceso(t_crear_proceso* msg) {
    uint32_t total_size = sizeof(t_header)
                        + sizeof(uint32_t) * 3    // pid, prioridad, path_length
                        + msg->path_length;
    t_buffer* buffer = buffer_create(total_size);
    t_header header  = { .opcode = OPCODE_CREATE_PROCESS,
                         .payload_size = total_size - sizeof(t_header) };
    buffer_add(buffer, &header, sizeof(t_header));
    buffer_add(buffer, &msg->pid, sizeof(uint32_t));
    buffer_add(buffer, &msg->prioridad, sizeof(uint32_t));
    buffer_add(buffer, &msg->path_length, sizeof(uint32_t));
    buffer_add(buffer, msg->path, msg->path_length);
    return buffer;
}
```

### 2.2 Manejo de Múltiples Clientes

Los servidores (Kernel Scheduler, Kernel Memory, Memory Stick) deben ser multihilo:

- Un hilo principal acepta conexiones
- Por cada nueva conexión se crea un hilo (o se asigna de un pool)
- Cada hilo atiende los mensajes entrantes de ese socket

### 2.3 Sincronización

- Las estructuras compartidas (colas de planificación, tabla de segmentos, lista de MS) deben protegerse con `pthread_mutex_t`
- Evitar condiciones de carrera al enviar/recibir por sockets compartidos

### 2.4 Recepción Parcial

`recv()` puede devolver menos bytes de los solicitados. Se debe iterar:

```c
int recv_all(int socket, void* buffer, size_t size) {
    size_t received = 0;
    while (received < size) {
        int r = recv(socket, (char*)buffer + received, size - received, 0);
        if (r <= 0) return r; // error o desconexión
        received += r;
    }
    return received;
}
```

Análogamente para `send_all()`.

### 2.5 Cierre de Conexiones

Al detectar `recv() == 0` (el peer se desconectó):

| Módulo que se desconecta | Acción |
|--------------------------|--------|
| Memory Stick | KM notifica a KS con `OPCODE_MEMORY_CORRUPTED` |
| CPU | KS marca la CPU como offline, desaloja el proceso si corresponde |
| IO | KS elimina la interfaz de IO |
| SWAP | KM marca SWAP como no disponible |

### 2.6 Descubrimiento de Memory Sticks por las CPUs

Estrategia definida:

1. Memory Stick se conecta a KM y envía `HANDSHAKE_MS` con `puerto_cpus`
2. KM almacena IP (del socket) y puerto
3. KM envía `OPCODE_NEW_MS_INFO` a todas las CPUs conectadas
4. Cada CPU establece conexión TCP al MS y realiza su handshake
