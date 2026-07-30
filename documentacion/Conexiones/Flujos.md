# Flujos de Comunicación

> Mensajes detallados en los documentos de cada par de módulos.

---

## 1. Inicio del Sistema

```
KM: Servidor iniciado (puerto N)

KS:   conecta a KM
KS → KM: OPCODE_HANDSHAKE_KS
KM → KS: OPCODE_ACK

MS:   conecta a KM
MS → KM: OPCODE_HANDSHAKE_MS (tamanio, puerto_cpus)
KM → MS: OPCODE_ACK
KM → KS: OPCODE_NEW_MS_AVAILABLE   (notifica más memoria)

SWAP: conecta a KM
SWAP → KM: OPCODE_HANDSHAKE_SWAP (block_size, swap_size)
KM → SWAP: OPCODE_ACK

CPU:  conecta a KS
CPU → KS: OPCODE_HANDSHAKE_CPU_KS (cpu_id)
KS → CPU: OPCODE_ACK

CPU:  conecta a KM
CPU → KM: OPCODE_HANDSHAKE_CPU_KM (cpu_id)
KM → CPU: OPCODE_ACK

KM → CPU: OPCODE_NEW_MS_INFO (ip, puerto)  ← por cada MS conectado
CPU:  conecta a cada MS
CPU → MS: OPCODE_HANDSHAKE_CPU_MS (cpu_id)
MS → CPU: OPCODE_ACK

IO_SLEEP:  conecta a KS
IO_SLEEP → KS: OPCODE_HANDSHAKE_IO ("SLEEP")
KS → IO_SLEEP: OPCODE_ACK

... (análogo para STDIN, STDOUT)
```

---

## 2. Creación de Proceso

```
Proceso actual ejecuta INIT_PROC "proceso2" 3

CPU → KM: OPCODE_SAVE_CONTEXT (pid=1, registros)
CPU → KS: OPCODE_PROCESS_RETURNED (pid=1, motivo="SYSCALL")
CPU → KS: OPCODE_SYSCALL_INIT_PROC (pid_hijo=2, prioridad=3, path="proceso2")

KS:   asigna PID=2, crea estructura, estado NEW → READY
KS → KM: OPCODE_CREATE_PROCESS (pid=2, prioridad=3, path="proceso2")
KM:   carga instrucciones, inicializa contexto en 0
KM → KS: OPCODE_ACK
KS:   agrega PID=2 a cola de READY
KS → CPU: OPCODE_EXECUTE_PROCESS (pid=2)
CPU → KM: OPCODE_GET_CONTEXT (pid=2)
KM → CPU: OPCODE_CONTEXT_RSP (registros en 0)
```

---

## 3. Ciclo de Instrucción

```
KS → CPU: OPCODE_EXECUTE_PROCESS (pid=5)

CPU → KM: OPCODE_GET_CONTEXT (pid=5)
KM → CPU: OPCODE_CONTEXT_RSP (registros)

loop:
    CPU → KM: OPCODE_FETCH_INSTRUCTION (pid=5, pc)
    KM → CPU: OPCODE_INSTRUCTION_RSP ("SET AX 6")

    CPU: Decodifica y ejecuta la instrucción

    if es syscall:
        CPU → KM: OPCODE_SAVE_CONTEXT (pid=5, registros)
        CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="SYSCALL")
        CPU → KS: OPCODE_SYSCALL_<...>
        break

    if interrupción recibida de KS:
        CPU → KM: OPCODE_SAVE_CONTEXT (pid=5, registros)
        CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="INTERRUPT_...")
        break

    if EXIT:
        CPU → KM: OPCODE_SAVE_CONTEXT (pid=5, registros)
        CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="EXIT")
        break

    if SEG_FAULT:
        CPU → KM: OPCODE_SAVE_CONTEXT (pid=5, registros)
        CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="SEG_FAULT")
        break

    pc++
```

---

## 4. Operación de IO (STDOUT)

```
La CPU encuentra STDOUT AX BX (AX contiene dir_lógica, BX contiene tamaño)

CPU → KM: OPCODE_SAVE_CONTEXT (registros actualizados)
CPU → KS: OPCODE_PROCESS_RETURNED (pid=5, motivo="SYSCALL")
CPU → KS: OPCODE_SYSCALL_STDOUT (pid=5, dir_log=0x100, tam=24)

KS:   cambia PID=5 a BLOCK, inicia timer de suspensión
KS:   busca CPU libre o encola el PID
KS → KM: OPCODE_READ_MEMORY (pid=5, dir_log=0x100, tam=24)
KM:   traduce dir_log → dir_física, particiona entre MS involucrados
      KM → MS: OPCODE_KM_MS_READ (dir_fis, tam)
      MS → KM: OPCODE_KM_MS_READ_RSP (datos)
      (repite si abarca múltiples MS, consolida)
KM → KS: OPCODE_READ_MEMORY_RSP (datos="Hola mundo")

KS → IO_STDOUT: OPCODE_IO_STDOUT (pid=5, datos="Hola mundo")
IO_STDOUT: imprime "Hola mundo" en pantalla y log
IO_STDOUT → KS: OPCODE_ACK

KS:   detiene timer de suspensión, cambia PID=5 a READY
KS:   (si hay CPU libre) KS → CPU: OPCODE_EXECUTE_PROCESS (pid=5)
```

---

## 5. Compactación

```
La CPU ejecuta MEM_ALLOC. KS reenvía a KM y KM detecta fragmentación.

CPU → KM: OPCODE_SAVE_CONTEXT
CPU → KS: OPCODE_PROCESS_RETURNED (motivo="SYSCALL")
CPU → KS: OPCODE_SYSCALL_MEM_ALLOC (pid=5, segment_id=3, tam=128)

KS → KM: OPCODE_CREATE_SEGMENT (pid=5, segment_id=3, tam=128)
KM:   espacio disponible pero no contiguo
KM → KS: OPCODE_COMPACT_REQUIRED (pid=5, segment_id=3, tam=128)

KS:   detiene planificación (no envía nuevos procesos)
KS → CPU1: OPCODE_INTERRUPT (tipo=INTERRUPT_COMPACTATION)
KS → CPU2: OPCODE_INTERRUPT (tipo=INTERRUPT_COMPACTATION)

CPU1 → KM: OPCODE_SAVE_CONTEXT
CPU1 → KS: OPCODE_PROCESS_RETURNED (motivo="INTERRUPT_COMPACTATION")
CPU2 → KM: OPCODE_SAVE_CONTEXT
CPU2 → KS: OPCODE_PROCESS_RETURNED (motivo="INTERRUPT_COMPACTATION")

KS:   confirma que todas las CPUs desalojaron
KS → KM: OPCODE_COMPACT_ACK

KM:   compacta memoria (reordena segmentos al inicio, actualiza tablas)
      (eventuales lecturas/escrituras entre MS durante el reordenamiento)

KM → KS: OPCODE_COMPACT_FINISHED

KS:   re-planifica (procesos desalojados van al inicio de READY)
KS → CPU1: OPCODE_EXECUTE_PROCESS (pid=...)
```

---

## 6. Suspensión y Des-suspensión

```
KS:   detecta que PID=7 superó SUSPENSION_TIMEOUT en BLOCK
KS:   cambia PID=7 de BLOCK a SUSP. BLOCK

KS → KM: OPCODE_SUSPEND_PROCESS (pid=7)
KM:   por cada segmento de PID=7:
    KM → SWAP: OPCODE_SWAP_WRITE (bloque=N, datos=segmento)
    SWAP → KM: OPCODE_ACK
    KM:   libera el segmento del Memory Stick correspondiente
KM → KS: OPCODE_ACK

... tiempo después ...

KM:   detecta espacio libre (compactación, nuevo MS, fin de procesos)
KM → KS: OPCODE_NEW_MS_AVAILABLE

KS:   recorre SUSP. READY por orden de prioridad (mayor primero)
KS → KM: OPCODE_UNSUSPEND_PROCESS (pid=7)
KM:   asigna nuevos segmentos en memoria, restaura desde SWAP
    KM → SWAP: OPCODE_SWAP_READ (bloque=N)
    SWAP → KM: OPCODE_SWAP_READ_RSP (datos)
    KM:   escribe los datos en el nuevo segmento del MS
KM → KS: OPCODE_UNSUSPEND_RESULT (pid=7, exito=1)
KS:   cambia PID=7 de SUSP. READY a READY
```
