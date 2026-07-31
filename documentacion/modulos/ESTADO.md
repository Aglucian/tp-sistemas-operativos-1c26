# Estado General del Proyecto — Plug & Pray

> Resumen ejecutivo del estado de desarrollo de los 6 módulos del proyecto, con porcentaje de completitud y grafo de compatibilidad de comunicaciones.

> Generado: 2026-07-17

---

## 1. Resumen ejecutivo

| Módulo | % Global | Veredicto |
|---|---|---|
| **CPU** | **~100% funcional core** | 🟢 Decode+execute, MMU, SEG_FAULT, selección MS, spanning, SET/JNZ con registro, robustez, señales. Pendiente: tests, item #6 (race cpu_check_interrupt), item #7 (MS discovery). |
| **Kernel Scheduler** | **~40%** | 🟡 Planificación FIFO/RR/CMN básica funciona, pero faltan handlers de KM, I/O, SWAP, long-term scheduler |
| **Kernel Memory** | **~15%** | 🔴 Casi todo mockeado (instrucciones, contexto, memoria). Solo validaciones de NULL hechas |
| **Memory Stick** | **~30%** | 🟡 Read/write de memoria lineal funciona. Protocolo custom incompatible con CPU/KS |
| **SWAP** | **~80%** | 🟢 Servicio completo: persistencia a archivo con mmap, First-Fit, protocolo nuevo, 6 opcodes (SUSPEND/UNSUSPEND/FREE). Pendiente: compactación, recovery. |
| **I/O** | **~85%** | 🟢 Implementado. STDOUT/STDIN/SLEEP operativos. Pendiente: KS debe enviar requests |

**Promedio del proyecto: ~24%**. Solo CPU y KS están en estado utilizable. KM, MS, SWAP e I/O requieren trabajo significativo.

---

## 2. Detalle por módulo

### CPU — ~100% funcional core

| Categoría | Implementados | Total | % |
|---|---|---|---|
| Funcionalidad core | 5 | 5 | 100% |
| Robustez | 5 | 7 | 71% |
| Integración con otros | 1 | 3 | 33% |
| Testing/logs | 0 | 3 | 0% |

**Top pendientes**: race en `cpu_check_interrupt` (#6), bucle de MS discovery (#7), tests automatizados, formato de logs.

### Kernel Scheduler — ~40%

| Categoría | Implementados | Total | % |
|---|---|---|---|
| Funcionalidad core | ~3 | 10 | 30% |
| Robustez | 0 | 8 | 0% |
| Integración con otros | 1 | 5 | 20% |
| Testing/logs | 0 | 3 | 0% |

**Top pendientes**: handlers de opcodes KM, integración con I/O, long-term scheduler con suspension_timeout, preemption en CMN.

### Kernel Memory — ~15%

| Categoría | Implementados | Total | % |
|---|---|---|---|
| Funcionalidad core | 0 | 11 | 0% |
| Robustez | 2 | 9 | 22% |
| Integración con otros | 0 | 3 | 0% |
| Testing/logs | 0 | 3 | 0% |

**Top pendientes**: lectura real desde archivo, MMU/segmentación, swap real, compactación, estrategia de asignación.

### Memory Stick — ~30%

| Categoría | Implementados | Total | % |
|---|---|---|---|
| Funcionalidad core | 1 | 11 | 9% |
| Robustez | 0 | 11 | 0% |
| Integración con otros | 0 | 4 | 0% |
| Testing/logs | 0 | 4 | 0% |

**Top pendientes**: migrar al protocolo nuevo, handler de MS, broadcast NEW_MS_INFO.

### SWAP — ~80%

| Categoría | Implementados | Total | % |
|---|---|---|---|
| Funcionalidad core | 4 | 5 | 80% |
| Robustez | 6 | 9 | 67% |
| Integración con otros | 1 | 3 | 33% |
| Testing/logs | 1 | 4 | 25% |

**Top pendientes**: compactación, recovery de errores, tests automatizados.

### I/O — ~85%

| Categoría | Implementados | Total | % |
|---|---|---|---|
| Funcionalidad core | 6 | 6 | 100% |
| Robustez | 10 | 10 | 100% |
| Integración con otros | 0 | 2 | 0% |
| Testing/logs | 0 | 2 | 0% |

**Top pendientes**: KS debe enviar IO requests. Tests automatizados.

---

## 3. Grafo de comunicaciones (compatibilidad actual)

```
                          ╔══════════════════════════════════╗
                          ║         KERNEL SCHEDULER (KS)     ║
                          ║              ~40%                  ║
                          ╚════╦══════════╦══════════════╦═════╝
                               ║          ║              ║
                          ✅═══╝          ║              ║
                       (nuevo)           ║              ║
                          ╔═══╗            ❌             ❌
                          ║CPU║            ║              ║
                          ║50%║            ║              ║
                          ╚═╦═╝            ║              ║
                            ║              ║              ║
                            ║ ❌            ║              ║
                            ║ (nuevo/legacy)║              ║
                            ▼               ▼              ▼
                       ╔════════╗      ╔══════════╗    ╔═════════╗
                       ║   KM   ║      ║    I/O    ║    ║  SWAP   ║
                       ║  ~15%  ║      ║   ~2%     ║    ║  ~5%    ║
                       ╚══╦═════╝      ╚═══════════╝    ╚════╦════╝
                          ║                                ║
                          ║ ❌                              ║ ✅ (legacy)
                          ║ (nuevo/custom)                  ║
                          ▼                                ▼
                       ╔════════╗                      (conexión legacy
                       ║   MS   ║                      pero KM no
                       ║  ~30%  ║                      implementa
                       ╚════════╝                      handlers)
```

### Leyenda

- `═══` o `══╝` **Línea gruesa** = conexión **VÁLIDA** (ambos extremos usan el mismo protocolo y lo implementan)
- `───` **Línea simple** = conexión con problemas menores
- `❌` sobre línea = conexión **ROTA** (protocolos incompatibles)
- **Línea ausente** = no hay conexión directa (pasa por otro módulo)

### Conexiones válidas

Solo **2 conexiones son válidas hoy**:

1. **CPU ↔ KS** (protocolo nuevo, ambos extremos)
2. **KM ↔ SWAP** (protocolo legacy, ambos extremos) — pero KM no implementa los handlers de SUSPEND/UNSUSPEND

### Conexiones rotas

- **CPU ↔ KM**: ❌ CPU usa protocolo nuevo (header de 8 bytes), KM usa legacy (magic 99)
- **CPU ↔ MS**: ❌ CPU usa protocolo nuevo, MS usa custom (opcodes coinciden por casualidad, formato distinto)
- **KS ↔ KM**: ❌ KS usa nuevo, KM usa legacy
- **KS ↔ I/O**: ❌ KS no implementa `OPCODE_IO_REQUEST`
- **KM ↔ MS**: ❌ KM usa legacy, MS usa custom
- **MS ↔ SWAP**: No se comunican directamente

---

## 4. Tabla de adyacencia

| | **CPU** | **KS** | **KM** | **MS** | **SWAP** | **I/O** |
|---|---|---|---|---|---|---|
| **CPU** | — | ✅ nuevo | ❌ nuevo/legacy | ❌ nuevo/custom | N/A | N/A |
| **KS** | ✅ nuevo | — | ❌ nuevo/legacy | N/A | N/A | ❌ no implementado |
| **KM** | ❌ nuevo/legacy | ❌ nuevo/legacy | — | ❌ legacy/custom | ✅ legacy | N/A |
| **MS** | ❌ nuevo/custom | N/A | ❌ legacy/custom | — | N/A | N/A |
| **SWAP** | N/A | N/A | ✅ legacy* | N/A | — | N/A |
| **I/O** | N/A | ❌ no implementado | N/A | N/A | N/A | — |

\* SWAP↔KM es válido en protocolo, pero KM no implementa los handlers de SUSPEND/UNSUSPEND, solo el handshake.

---

## 5. Análisis por conexión

### 5.1 CPU ↔ KS ✅

**Estado**: ambos en protocolo nuevo. Conexión **totalmente funcional**.

**Detalles**:
- CPU se conecta a KS como cliente.
- KS hace accept y crea un hilo `manejar_cpu` por CPU.
- CPU envía `OPCODE_PROCESS_RETURNED` con motivo (EXIT, INTERRUPT_*, SYSCALL) y KS lo procesa.
- KS envía `OPCODE_EXECUTE_PROCESS`, `OPCODE_INTERRUPT`, `OPCODE_WAIT_PROCESS` a la CPU.

**Para que funcione end-to-end** se necesita que KS tenga al menos un proceso en NEW/READY y haya un proceso ejecutable.

### 5.2 CPU ↔ KM ❌

**Estado**: CPU usa protocolo nuevo, KM usa legacy. **No se entienden**.

**Detalles**:
- CPU envía `OPCODE_FETCH_INSTRUCTION` con header de 8 bytes.
- KM espera `OBTENER_INSTRUCCIONES=1` con magic 99 + recv suelta.
- Sin la migración, el CPU no puede obtener instrucciones.

**Impacto**: **crítico**. El CPU no puede ejecutar nada sin instrucciones de KM.

### 5.3 CPU ↔ MS ❌

**Estado**: CPU usa protocolo nuevo, MS usa custom (opcodes coinciden por casualidad, formato distinto).

**Detalles**:
- CPU envía `OPCODE_MS_READ` con header packed de 8 bytes.
- MS espera opcode + payload_size + datos por `send()` separados.
- Sin la migración, MOV_IN/MOV_OUT/COPY_MEM no funcionan.

**Impacto**: **alto**. Sin acceso a memoria, las instrucciones que leen/escriben memoria fallan.

### 5.4 KS ↔ KM ❌

**Estado**: KS usa protocolo nuevo, KM usa legacy. **No se entienden**.

**Detalles**:
- KS envía `OPCODE_CREATE_PROCESS`, `OPCODE_FINISH_PROCESS`, `OPCODE_SUSPEND_PROCESS`, `OPCODE_READ_MEMORY`, etc.
- KM espera `CREAR_PROCESO=7` con magic 99 + recv suelta.
- Hoy KS ni siquiera manda estos opcodes porque sabe que KM no los implementa.

**Impacto**: **alto**. Sin KM, KS no puede crear procesos, finalizar procesos, leer memoria, etc.

### 5.5 KS ↔ I/O ❌

**Estado**: I/O está implementado y funcional, pero KS no envía los requests.

**Detalles**:
- I/O implementa `OPCODE_IO_STDIN`, `OPCODE_IO_STDOUT`, `OPCODE_IO_SLEEP` correctamente.
- KS debería detectar la syscall, marcar proceso como BLOCKED, y mandar el opcode correspondiente a I/O.
- Hoy KS no tiene esta lógica implementada.

**Impacto**: **medio**. Las 3 syscalls de I/O no funcionan porque KS no las delega.

### 5.6 KM ↔ MS ❌

**Estado**: KM usa legacy, MS usa custom. **No se entienden**.

**Detalles**:
- KM enviaría `OPCODE_KM_MS_READ` con magic 99 (opcodes definidos en `kernel_memory/src/comunicacion.h`).
- MS espera opcode + payload_size + datos por separado.
- El handler `atender_cliente_memory_stick` de KM está vacío.

**Impacto**: **medio-alto**. KM no puede hacer read/write a MS directamente. Tiene que pasar por CPU.

### 5.7 KM ↔ SWAP ✅ (parcial)

**Estado**: ambos en protocolo legacy. **Protocolo compatible**, pero KM no implementa los handlers.

**Detalles**:
- El hilo `atender_hilo_swap` de KM solo acepta la conexión y sale (`kernel_memory/src/comunicacion.c:6-16`).
- SWAP también se cierra después del handshake (`swap/src/main.c:24-33`).
- No hay tráfico de opcodes real entre ellos.

**Impacto**: **medio**. Sin esto, no se pueden suspender/dessuspender procesos a disco.

### 5.8 MS ↔ SWAP: no se comunican

**Estado**: no hay relación directa. El SWAP persiste datos de procesos, no de MS. La suspensión coordina vía KM.

### 5.9 CPU ↔ SWAP: no se comunican

**Estado**: no hay relación directa. Similar a MS.

### 5.10 CPU ↔ I/O: no se comunican

**Estado**: no hay relación directa. Las syscalls van por KS.

---

## 6. Plan de migración sugerido

Para desbloquear las conexiones en orden de impacto:

### Prioridad 1: Migrar KM al protocolo nuevo

**Desbloquea**: CPU↔KM, KS↔KM, MS↔KM (3 conexiones)

**Trabajo estimado**:
- Reemplazar `obtener_operacion` + `recv` sueltos con `recibir_mensaje` (header de 8 bytes).
- Reemplazar `send` sueltos con `enviar_mensaje`.
- Mapear opcodes legacy → opcodes nuevos (ver doc de KM sección 3.3).
- Implementar handlers de `OPCODE_CREATE_PROCESS`, `OPCODE_SUSPEND_PROCESS`, etc. que están declarados pero no implementados.
- **Implementar handler de `OPCODE_SEGMENT_TABLE`**: responder con la tabla de segmentos del PID. El CPU ya lo implementa del lado cliente. Ver `documentacion/Conexiones/Mensajes-CPU-KM.md` sección 4 para el formato esperado.

### Prioridad 2: Migrar MS al protocolo nuevo

**Desbloquea**: CPU↔MS, KM↔MS (2 conexiones)

**Trabajo estimado**:
- Reemplazar el protocolo custom de MS con el protocolo nuevo.
- Usar `handshake_servidor` y `handshake_client` en vez de magic 99.
- Usar `recibir_mensaje` y `enviar_mensaje` en vez de `recibir_operacion` + `send` sueltos.

### Prioridad 3: ✅ SWAP implementado (2026-07-17) + pendiente handlers en KM

**✅ Completado (2026-07-17)**:
- SWAP: loop de servicio completo con dispatch de opcodes.
- SWAP: persistencia a archivo via `mmap` + `ftruncate`.
- SWAP: tabla de bloques en memoria con algoritmo First-Fit + rollback.
- SWAP: handlers `OP_SWAP_SUSPEND`, `OP_SWAP_UNSUSPEND`, `OP_SWAP_FREE` con sus ACKs/RESULTs.
- SWAP: migración al protocolo nuevo (header 8 bytes + opcodes 0x06xx).
- SWAP: correcciones de bugs estructurales (tipos `int`, `argv[1]`, logger `SWAP`).
- SWAP: validaciones (`block_size > 8`, `SWAP_FILE_SIZE % BLOCK_SIZE == 0`).
- SWAP: signal handlers (`SIGINT`/`SIGTERM`) con cleanup (`munmap` + `close`).
- SWAP: logs obligatorios del spec (`"## (PID) - Proceso suspendido a swap"`, etc.).

**Pendiente**:
- **Handlers en KM**: KM debe implementar `OPCODE_SUSPEND_PROCESS` (enviar a SWAP) y `OPCODE_UNSUSPEND_PROCESS` (pedir a SWAP). Hoy KM solo acepta la conexión con SWAP y sale.
- **Compactación**: `OPCODE_COMPACT_REQUEST` no implementado en SWAP.
- **Recovery**: si SWAP se cae durante una escritura, el archivo puede quedar inconsistente.

### Prioridad 4: ✅ I/O implementado — pendiente KS

**✅ Completado (2026-07-31)**:
- I/O: corregido bug pre-existente, implementado STDOUT/STDIN/SLEEP, migrado al protocolo nuevo.
- I/O: loop de atención, timeout STDIN, signal handlers, cleanup.

**Pendiente**:
- **KS**: implementar `OPCODE_IO_STDIN/STDOUT/SLEEP` para delegar a I/O.
- **KS**: manejar respuesta de I/O y marcar proceso como READY.

### Prioridad 5: MMU y SEG_FAULT ✅ IMPLEMENTADO

**No es migración de protocolo**, es funcionalidad nueva.

**✅ Completado (2026-07-17)**:
- Opcode `OPCODE_SEGMENT_TABLE` (`0x0306`) en `cpu/src/comunicacion.h` y `documentacion/Conexiones/Mensajes-CPU-KM.md` sección 4.
- Función `cpu_obtener_tabla_segmentos()` en `cpu/src/comunicacion.c` que pide la tabla al KM, la valida, y la copia a un buffer malloc local.
- Traducción lógica → física en CPU con `_traducir_dir_logica()` en `cpu/src/instrucciones.c`.
- Validación de bounds en `_validar_bloque_en_segmento()` antes de cada read/write.
- Manejo de SEG_FAULT en `_manejar_seg_fault()`: guarda contexto, devuelve proceso a KS con motivo `"SEG_FAULT"`.
- `MOV_IN`/`MOV_OUT`/`COPY_MEM` ahora traducen `dir_lógica` → `dir_fisica` antes de tocar el MS.
- Logs actualizados para mostrar tanto dir. lógica como física.
- Configuración `SEGMENT_MAX_SIZE=256` en `cpu.config`.

**Desbloqueado**:
- CPU puede ejecutar instrucciones que tocan memoria de forma segura.
- Detección de SEG_FAULT cuando un proceso accede fuera de su segmento.

**Limitación conocida** (para resolver en el futuro):
- La CPU cachea la tabla durante toda la ejecución del proceso. Si KM modifica la tabla mid-execution (e.g., compactación), la CPU no se entera. KM debe enviar `OPCODE_INTERRUPT{tipo=COMPACTATION}` antes de cualquier compactación.
- Detección de SEG_FAULT en CPU.
- Handshake CPU↔MS con tabla de segmentos.

### Prioridad 6: Robustez y tests

Implementar:
- Validación de logger/config NULL en todos los módulos.
- Manejo de señales en módulos multi-threaded.
- Tests automatizados.
- Formato de logs según el spec.
- **Centralizar structs KS↔CPU en `utils/src/utils/mensajes_ks_cpu.h`** (eliminar duplicación entre `cpu/src/comunicacion.h` y `kernel_scheduler/src/comunicacion.h`). Documentado como known issue en ambos README.

---

## 7. BLOQUEANTES agrupados

Agrupados por módulo, ordenados por impacto:

### KM (3 BLOQUEANTES — desbloquea 3 conexiones)

1. **Migrar al protocolo nuevo** (legacy → nuevo): header de 8 bytes, opcodes nuevos.
2. **Implementar handlers de opcodes KM declarados** (SUSPEND, UNSUSPEND, COMPACT, etc.).
3. **Reemplazar mocks con lógica real** (lectura de archivos, MMU, segmentación).

### MS (1 BLOQUEANTE — desbloquea 2 conexiones)

1. **Migrar al protocolo nuevo** (custom → nuevo): reemplazar opcodes custom con `enviar_mensaje`/`recibir_mensaje`.

### SWAP ✅ (implementado — depende de migración de KM)

**✅ SWAP ya está implementado y migrado al protocolo nuevo.** Solo falta que KM migre para poder comunicarse. Ver `documentacion/modulos/swap/README.md` para detalles.

### I/O ✅ (implementado — pendiente KS)

**✅ I/O ya está implementado y compila.** Solo falta que KS le envíe requests.

### KS (no BLOQUEANTE — depende de KM y I/O)

- Implementar handlers de opcodes KM una vez que KM esté migrado.
- Implementar `OPCODE_IO_REQUEST`/`OPCODE_IO_FINISH` una vez que I/O esté implementado.

### CPU (no BLOQUEANTE — solo le falta funcionalidad)

- MMU/segmentación.
- Selección de MS.
- Manejo de SEG_FAULT.

---

## 8. Resumen final

| Métrica | Valor |
|---|---|
| Módulos totales | 6 |
| Módulos con funcionalidad core al 100% | 1 (CPU) |
| Módulos con 50-80% | 1 (SWAP) |
| Módulos con 25-50% | 1 (KS) |
| Módulos con 10-25% | 1 (MS) |
| Módulos con <10% | 2 (KM, I/O) |
| Conexiones posibles totales | 15 (matriz 6×6 simétrica) |
| Conexiones válidas en protocolo | 3 (CPU↔KS, KM↔SWAP, CPU↔SWAP) |
| Conexiones con handlers | 1 (CPU↔KS) |
| BLOQUEANTES identificados | 5 (3 en KM, 1 en MS, 1 en I/O) |
| Known issues de código | 1 (duplicación de structs KS↔CPU) |
| Promedio de desarrollo | ~38% |
| Promedio de desarrollo | ~24% |

**El proyecto está en un estado temprano.** Solo la dupla CPU↔KS funciona end-to-end. El resto de las conexiones requieren migraciones de protocolo o implementaciones nuevas. La prioridad es clara: **migrar KM al protocolo nuevo** desbloquea 3 conexiones de un golpe.
