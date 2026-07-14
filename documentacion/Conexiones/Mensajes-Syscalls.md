# Mensajes — Syscalls (CPU → Kernel Scheduler)

> Protocolo general definido en [`Comunicacion.md`](Comunicacion.md).

Cuando la CPU encuentra una instrucción de tipo syscall durante el ciclo de ejecución:

1. Guarda el contexto en Kernel Memory (`OPCODE_SAVE_CONTEXT`)
2. Envía a Kernel Scheduler `OPCODE_PROCESS_RETURNED` con motivo `"SYSCALL"`
3. Inmediatamente después envía el mensaje de syscall específico

El Kernel Scheduler procesa la syscall, mueve el proceso a la cola correspondiente (BLOCK, READY, etc.) y eventualmente asigna el siguiente proceso a ejecutar.

---

## 1. MUTEX_CREATE

```c
#define OPCODE_SYSCALL_MUTEX_CREATE  0x0801

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[]; // nombre_length bytes
} __attribute__((packed)) t_syscall_mutex_create;
```

---

## 2. MUTEX_LOCK

```c
#define OPCODE_SYSCALL_MUTEX_LOCK    0x0802

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[];
} __attribute__((packed)) t_syscall_mutex_lock;
```

---

## 3. MUTEX_UNLOCK

```c
#define OPCODE_SYSCALL_MUTEX_UNLOCK  0x0803

typedef struct {
    uint32_t pid;
    uint32_t nombre_length;
    char     nombre[];
} __attribute__((packed)) t_syscall_mutex_unlock;
```

---

## 4. MEM_ALLOC

```c
#define OPCODE_SYSCALL_MEM_ALLOC     0x0804

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_mem_alloc;
```

---

## 5. MEM_FREE

```c
#define OPCODE_SYSCALL_MEM_FREE      0x0805

typedef struct {
    uint32_t pid;
    uint32_t segment_id;
} __attribute__((packed)) t_syscall_mem_free;
```

---

## 6. SLEEP (syscall)

```c
#define OPCODE_SYSCALL_SLEEP         0x0806

typedef struct {
    uint32_t pid;
    uint32_t tiempo_ms;
} __attribute__((packed)) t_syscall_sleep;
```

---

## 7. STDOUT (syscall)

La CPU extrae el valor de los registros indicados y envía dirección lógica y tamaño ya resueltos.

```c
#define OPCODE_SYSCALL_STDOUT        0x0807

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_stdout;
```

---

## 8. STDIN (syscall)

```c
#define OPCODE_SYSCALL_STDIN         0x0808

typedef struct {
    uint32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;
} __attribute__((packed)) t_syscall_stdin;
```

---

## 9. INIT_PROC

```c
#define OPCODE_SYSCALL_INIT_PROC     0x0809

typedef struct {
    uint32_t pid_hijo;
    uint32_t prioridad;
    uint32_t path_length;
    char     path[]; // path_length bytes
} __attribute__((packed)) t_syscall_init_proc;
```

**Nota:** `pid_hijo` es el nuevo PID asignado por el Kernel Scheduler al crear el proceso hijo.

---

## 10. EXIT

```c
#define OPCODE_SYSCALL_EXIT          0x080A

typedef struct {
    uint32_t pid;
} __attribute__((packed)) t_syscall_exit;
```
