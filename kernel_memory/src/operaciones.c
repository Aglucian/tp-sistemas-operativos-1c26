#include "operaciones.h"
#include "comunicacion.h"
#include "utils.h"
#include <commons/string.h>
#include <limits.h>

t_bitarray* bitmap_swap = NULL;
void* bitmap_buffer = NULL;
uint32_t cantidad_total_bloques_swap = 0;

// ==========================================
// OPERACIONES DE INSTRUCCIONES
// ==========================================

t_list* obtener_lista_instrucciones(char* path) {
    char* path_absoluto;
    if (path[0] == '/') {
        path_absoluto = strdup(path);
    } else {
        path_absoluto = string_from_format(
            "%s/%s",
            config_kernel_memory.scripts_basepath,
            path
        );
    }

    FILE* archivo = fopen(path_absoluto, "r");

    if (archivo == NULL) {
        log_error(logger, "No se pudo abrir el archivo de pseudocódigo en: %s", path_absoluto);
        free(path_absoluto);
        return NULL;
    }

    t_list* instrucciones = list_create();
    char* linea = NULL;
    size_t capacidad = 0;
    ssize_t longitud;

    while ((longitud = getline(&linea, &capacidad, archivo)) != -1) {
        while (longitud > 0 &&
               (linea[longitud - 1] == '\n' || linea[longitud - 1] == '\r')) {
            linea[--longitud] = '\0';
        }

        if (longitud > 0) {
            list_add(instrucciones, string_duplicate(linea));
        }
    }

    free(linea);
    fclose(archivo);
    free(path_absoluto);

    return instrucciones;
}

// CREAR PROCESO

//creamos la estructura
t_proceso_memoria* crear_proceso_memoria(int pid, const char* path_relativo) {
    t_proceso_memoria* proceso = malloc(sizeof(t_proceso_memoria));

    if (proceso == NULL) {
        return NULL;
    }

    proceso->contexto = malloc(sizeof(t_contexto_ejecucion));

    if (proceso->contexto == NULL) {
        free(proceso);
        return NULL;
    }

    proceso->pid = pid;

    char* path_final;
    if (path_relativo[0] == '/') {
        path_final = strdup(path_relativo);
    } else {
        path_final = string_from_format("%s/%s", config_kernel_memory.scripts_basepath, path_relativo);
    }
    proceso->path_instrucciones = path_final;

    if (proceso->path_instrucciones == NULL) {
        free(proceso->contexto);
        free(proceso);
        return NULL;
    }

    proceso->instrucciones = obtener_lista_instrucciones(proceso->path_instrucciones);

    if (proceso->instrucciones == NULL) {
        free(proceso->path_instrucciones);
        free(proceso->contexto);
        free(proceso);
        return NULL;
    }

    proceso->suspendido = false;

    proceso->contexto->pid = pid;
    proceso->contexto->tabla_segmentos = list_create();

    if (proceso->contexto->tabla_segmentos == NULL) {
        list_destroy_and_destroy_elements(proceso->instrucciones, free);
        free(proceso->path_instrucciones);
        free(proceso->contexto);
        free(proceso);
        return NULL;
    }

    proceso->contexto->registros = (t_registros) {
        .pc = 0,
        .ax = 0,
        .bx = 0,
        .cx = 0,
        .dx = 0,
        .eax = 0,
        .ebx = 0,
        .ecx = 0,
        .edx = 0,
        .si = 0,
        .di = 0
    };

    return proceso;
}

//registramos el proceso
bool registrar_proceso(int pid, const char* path_relativo) {
    t_proceso_memoria* proceso = crear_proceso_memoria(pid, path_relativo);

    if (proceso == NULL) {
        log_error(logger, "No se pudo crear el proceso PID %d",pid);
        return false;
    }

    pthread_mutex_lock(&mutex_procesos);

    if (buscar_proceso_por_pid(pid) != NULL) {
        pthread_mutex_unlock(&mutex_procesos);

        liberar_segmentos_proceso(proceso);

        if (proceso->instrucciones != NULL) {
            list_destroy_and_destroy_elements(proceso->instrucciones, free);
        }

        free(proceso->path_instrucciones);
        free(proceso);

        log_error(logger, "Ya existe un proceso con PID %d",pid);
        return false;
    }

    list_add(procesos, proceso);
    pthread_mutex_unlock(&mutex_procesos);

    log_info(logger,"## PID: %d - Proceso Creado",pid);

    return true;
}

bool existe_proceso(int pid) {
    bool existe = false;

    // Bloqueamos mutex
    pthread_mutex_lock(&mutex_procesos);

    int cant_procesos = list_size(procesos);
    
    // Iteramos a mano
    for (int i = 0; i < cant_procesos; i++) {
        t_proceso_memoria* proceso = list_get(procesos, i);
        
        if (proceso->pid == pid) {
            existe = true;
            break;
        }
    }
    // Desbloqueamos mutex
    pthread_mutex_unlock(&mutex_procesos);

    return existe;
}

void atender_creacion_proceso(const void* payload, uint32_t payload_size, int socket) {
    (void) socket;
    uint32_t pid;
    uint32_t prioridad;
    uint32_t path_length;
    const uint32_t tamanio_metadatos =
        sizeof(pid) + sizeof(prioridad) + sizeof(path_length);

    if (payload == NULL ||
        payload_size < tamanio_metadatos) {

        log_error(logger, "Error al recibir los datos para crear el proceso");
        return;
    }

    const uint8_t* bytes = payload;
    memcpy(&pid, bytes, sizeof(pid));
    memcpy(&prioridad, bytes + sizeof(pid), sizeof(prioridad));
    memcpy(
        &path_length,
        bytes + sizeof(pid) + sizeof(prioridad),
        sizeof(path_length)
    );

    uint32_t bytes_restantes = payload_size - tamanio_metadatos;

    if (path_length == 0 || path_length != bytes_restantes) {
        log_error(logger, "Longitud de path inválida para crear el proceso");
        return;
    }

    char* path_relativo = malloc((size_t) path_length + 1);

    if (path_relativo == NULL) {

        log_error(logger, "Error al recibir el path del proceso PID %u", pid);
        return;
    }

    memcpy(
        path_relativo,
        bytes + tamanio_metadatos,
        (size_t) path_length);
    path_relativo[path_length] = '\0';

    bool proceso_registrado = registrar_proceso((int) pid, path_relativo);

    free(path_relativo);
    (void) prioridad;

    if (proceso_registrado &&
        !enviar_al_scheduler(OPCODE_ACK, NULL, 0)) {
        log_error(logger, "No se pudo confirmar la creación del proceso PID %u", pid);
    }
}

//CREAR SEGMENTO

t_resultado_segmento crear_segmento(int pid, int id_segmento, uint32_t tamanio) {
    
    if (tamanio == 0 || tamanio > config_kernel_memory.segment_max_size) {
        return ERROR_SEGMENTO;
    }

    pthread_mutex_lock(&mutex_procesos);

    t_proceso_memoria* proceso = buscar_proceso_por_pid(pid);

    if (proceso == NULL || existe_segmento(proceso, id_segmento)) {

        pthread_mutex_unlock(&mutex_procesos);
        return ERROR_SEGMENTO;
    }

    pthread_mutex_lock(&mutex_huecos);

    t_hueco* hueco = seleccionar_hueco(tamanio);

    if (hueco != NULL) {
        bool segmento_asignado = asignar_segmento(proceso, id_segmento, tamanio, hueco);

        pthread_mutex_unlock(&mutex_huecos);
        pthread_mutex_unlock(&mutex_procesos);

        return segmento_asignado
            ? SEGMENTO_CREADO
            : ERROR_SEGMENTO;
    }

    uint32_t espacio_total = obtener_espacio_libre_total();

    pthread_mutex_unlock(&mutex_huecos);
    pthread_mutex_unlock(&mutex_procesos);

    if (espacio_total >= tamanio) {
        return NECESITA_COMPACTACION;
    }

    return SIN_MEMORIA;
}

bool asignar_segmento(t_proceso_memoria* proceso, int id_segmento, uint32_t tamanio, t_hueco* hueco) {
    if (proceso == NULL ||
        proceso->contexto == NULL ||
        proceso->contexto->tabla_segmentos == NULL ||
        hueco == NULL ||
        tamanio == 0 ||
        hueco->tamanio < tamanio) {

        return false;
    }

    t_segmento* segmento = malloc(sizeof(t_segmento));

    if (segmento == NULL) {
        log_error(
            logger,
            "No se pudo reservar memoria para el segmento %d del PID %d",
            id_segmento,
            proceso->pid
        );

        return false;
    }

    segmento->id_segmento = id_segmento;
    segmento->base = hueco->base;
    segmento->tamanio = tamanio;

    list_add(proceso->contexto->tabla_segmentos, segmento);

    if (hueco->tamanio == tamanio) {
        list_remove_element(huecos_libres, hueco);
        free(hueco);
    } else {
        hueco->base += tamanio;
        hueco->tamanio -= tamanio;
    }

    log_info(
        logger,
        "## PID: %d - Segmento Creado: %d - Base: %u - Tamaño: %u",
        proceso->pid,
        id_segmento,
        segmento->base,
        segmento->tamanio
    );

    return true;
}

uint32_t obtener_espacio_libre_total(void) {
    uint32_t espacio_total = 0;

    for (int i = 0; i < list_size(huecos_libres); i++) {
        t_hueco* hueco = list_get(huecos_libres, i);

        if (hueco != NULL) {
            espacio_total += hueco->tamanio;
        }
    }

    return espacio_total;
}

void atender_creacion_segmento(const void* payload, uint32_t payload_size, int socket) {
    (void) socket;
    int32_t pid;
    int32_t id_segmento;
    uint32_t tamanio;

    if (payload == NULL ||
        payload_size != sizeof(pid) + sizeof(id_segmento) + sizeof(tamanio)) {
        log_error(logger, "Tamaño inválido para crear segmento: %u", payload_size);
        enviar_al_scheduler(OPCODE_ACK, NULL, 0);
        return;
    }

    const uint8_t* bytes = payload;
    memcpy(&pid, bytes, sizeof(pid));
    memcpy(&id_segmento, bytes + sizeof(pid), sizeof(id_segmento));
    memcpy(
        &tamanio,
        bytes + sizeof(pid) + sizeof(id_segmento),
        sizeof(tamanio));

    t_resultado_segmento resultado = crear_segmento(pid, id_segmento, tamanio);

    if (resultado == SEGMENTO_CREADO) {
        if (!enviar_al_scheduler(OPCODE_ACK, NULL, 0)) {
            log_error(logger, "No se pudo confirmar la creación del segmento %d", id_segmento);
        }
        return;
    }

    if (resultado == NECESITA_COMPACTACION) {
        t_compact_required respuesta = {
            .pid = (uint32_t) pid,
            .segment_id = (uint32_t) id_segmento,
            .tamanio = tamanio
        };

        if (!enviar_al_scheduler(
                OPCODE_COMPACT_REQUIRED,
                &respuesta,
                sizeof(respuesta))) {
            log_error(logger, "No se pudo solicitar compactación al Kernel Scheduler");
        }
        return;
    }

    log_error(logger, "No se pudo crear segmento %d para PID %d (resultado=%d)",
        id_segmento, pid, resultado);
    enviar_al_scheduler(OPCODE_ACK, NULL, 0);
}

t_proceso_memoria* buscar_proceso_por_pid(int pid) {
    for (int i = 0; i < list_size(procesos); i++) {
        t_proceso_memoria* proceso = list_get(procesos, i);

        if (proceso->pid == pid) {
            return proceso;
        }
    }

    return NULL;
}

bool existe_segmento(t_proceso_memoria* proceso, int id_segmento) {
    t_list* tabla = proceso->contexto->tabla_segmentos;

    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* segmento = list_get(tabla, i);

        if (segmento->id_segmento == id_segmento) {
            return true;
        }
    }

    return false;
}

t_hueco* seleccionar_hueco(uint32_t tamanio) {
    if (strcmp(config_kernel_memory.allocation_strategy, "BEST") == 0) {
        return seleccionar_hueco_best_fit(tamanio);
    }

    if (strcmp(config_kernel_memory.allocation_strategy, "WORST") == 0) {
        return seleccionar_hueco_worst_fit(tamanio);
    }
    log_error(logger,"Estrategia de asignación desconocida: %s",config_kernel_memory.allocation_strategy);

    return NULL;
}

// algoritmos de seleccion de huecos
//Best Fit elige el hueco mas chico que alcance para guardar el segmento
t_hueco* seleccionar_hueco_best_fit(uint32_t tamanio) {
    t_hueco* mejor_hueco = NULL;

    for (int i = 0; i < list_size(huecos_libres); i++) {
        t_hueco* hueco = list_get(huecos_libres, i);

        if (hueco->tamanio < tamanio) {
            continue;
        }

        if (mejor_hueco == NULL || hueco->tamanio < mejor_hueco->tamanio) {
            mejor_hueco = hueco;
        }
    }

    return mejor_hueco;
}

//Worst Fit elige el hueco mas grande disponible que alcance para guardar el segmento
t_hueco* seleccionar_hueco_worst_fit(uint32_t tamanio) {
    t_hueco* peor_hueco = NULL;

    for (int i = 0; i < list_size(huecos_libres); i++) {
        t_hueco* hueco = list_get(huecos_libres, i);

        if (hueco->tamanio < tamanio) {
            continue;
        }

        if (peor_hueco == NULL || hueco->tamanio > peor_hueco->tamanio) {

            peor_hueco = hueco;
        }
    }

    return peor_hueco;
}

// ELIMINAR SEGMENTO

void atender_eliminacion_segmento(const void* payload, uint32_t payload_size, int socket) {
    (void) socket;

    int32_t pid;
    int32_t id_segmento;

    if (payload == NULL ||
        payload_size != sizeof(pid) + sizeof(id_segmento)) {
        log_error(logger, "Tamaño inválido para eliminar segmento: %u", payload_size);
        return;
    }

    const uint8_t* bytes = payload;
    memcpy(&pid, bytes, sizeof(pid));
    memcpy(&id_segmento, bytes + sizeof(pid), sizeof(id_segmento));

    eliminar_segmento(pid, id_segmento);

    if (!enviar_al_scheduler(OPCODE_ACK, NULL, 0)) {
        log_error(logger, "No se pudo confirmar la eliminación del segmento %d", id_segmento);
    }
}

t_resultado_segmento eliminar_segmento(int pid,int id_segmento) {
    pthread_mutex_lock(&mutex_procesos);

    t_proceso_memoria* proceso = buscar_proceso_por_pid(pid);

    if (proceso == NULL) {
        pthread_mutex_unlock(&mutex_procesos);
        return ERROR_SEGMENTO;
    }

    t_segmento* segmento = buscar_segmento_por_id(proceso, id_segmento);

    if (segmento == NULL) {
        pthread_mutex_unlock(&mutex_procesos);
        return ERROR_SEGMENTO;
    }

    t_hueco* nuevo_hueco = malloc(sizeof(t_hueco));

    if (nuevo_hueco == NULL) {
        pthread_mutex_unlock(&mutex_procesos);
        return ERROR_SEGMENTO;
    }

    nuevo_hueco->base = segmento->base;
    nuevo_hueco->tamanio = segmento->tamanio;

    list_remove_element(proceso->contexto->tabla_segmentos,segmento);

    pthread_mutex_lock(&mutex_huecos);
    list_add(huecos_libres, nuevo_hueco);
    pthread_mutex_unlock(&mutex_huecos);

    pthread_mutex_unlock(&mutex_procesos);

    log_info(logger,"PID: %d - Segmento eliminado: %d - Base: %u - Tamaño: %u",
        pid,
        id_segmento,
        segmento->base,
        segmento->tamanio
    );

    free(segmento);

    return SEGMENTO_ELIMINADO;
}

t_segmento* buscar_segmento_por_id(t_proceso_memoria* proceso,int id_segmento){
    t_list* tabla = proceso->contexto->tabla_segmentos;

    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* segmento = list_get(tabla, i);

        if (segmento->id_segmento == id_segmento) {
            return segmento;
        }
    }

    return NULL;
}

//COMPACTACION

// compara dos segmentos segun su base global
bool segmento_tiene_menor_base(void* elemento_a, void* elemento_b) {
    t_segmento* segmento_a = (t_segmento*) elemento_a;
    t_segmento* segmento_b = (t_segmento*) elemento_b;

    return segmento_a->base < segmento_b->base;
}

// crea una lista auxiliar con todos los segmentos.
t_list* obtener_todos_los_segmentos(void) {
    t_list* segmentos = list_create();

    if (segmentos == NULL) {
        return NULL;
    }

    for (int i = 0; i < list_size(procesos); i++) {
        t_proceso_memoria* proceso = list_get(procesos, i);

        if (proceso->suspendido) {
            continue;
        }

        list_add_all(
            segmentos,
            proceso->contexto->tabla_segmentos
        );
    }

    return segmentos;
}

// busca el Memory Stick que contiene una direccion fisica global
t_memory_stick* buscar_memory_stick(uint32_t direccion_global) {
    t_memory_stick* encontrado = NULL;

    pthread_mutex_lock(&mutex_memory_sticks);

    for (int i = 0; i < list_size(memory_sticks); i++) {
        t_memory_stick* stick = list_get(memory_sticks, i);

        uint32_t inicio = stick->base_global;
        uint32_t fin = inicio + stick->tamanio;

        if (stick->disponible &&
            direccion_global >= inicio &&
            direccion_global < fin) {
            encontrado = stick;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_memory_sticks);

    return encontrado;
}

static bool memory_stick_disponible(t_memory_stick* stick) {
    pthread_mutex_lock(&mutex_memory_sticks);
    bool disponible = stick->disponible;
    pthread_mutex_unlock(&mutex_memory_sticks);

    return disponible;
}

// envia un pedido de lectura al Memory Stick
// Protocolo enviado:
// OPCODE_KM_MS_READ
// payload_size
// direccion_local
// tamanio
//
// Respuesta esperada:
// OPCODE_KM_MS_READ_RSP
// payload_size
// tamanio
// bytes
bool leer_desde_memory_stick(t_memory_stick* stick,uint32_t direccion_local,uint32_t tamanio,void* destino) {
    t_header header = {
        .opcode = OPCODE_KM_MS_READ,
        .payload_size = sizeof(uint32_t) * 2
    };

    t_header header_respuesta;
    uint32_t tamanio_respuesta;

    pthread_mutex_lock(&stick->mutex_socket);

    if (!memory_stick_disponible(stick)) {
        pthread_mutex_unlock(&stick->mutex_socket);
        return false;
    }

    bool envio_exitoso = enviar_todo(stick->socket,&header,sizeof(header)) &&
        enviar_todo(stick->socket,&direccion_local,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,&tamanio,sizeof(uint32_t));

    if (!envio_exitoso) {
        manejar_desconexion_memory_stick(stick->socket);
        pthread_mutex_unlock(&stick->mutex_socket);

        log_error(logger,"No se pudo enviar la lectura al Memory Stick");

        return false;
    }

    bool encabezado_recibido =
        recibir_todo(stick->socket,&header_respuesta,sizeof(header_respuesta)) &&
        recibir_todo(stick->socket,&tamanio_respuesta,sizeof(uint32_t));

    if (!encabezado_recibido ||
        header_respuesta.opcode != OPCODE_KM_MS_READ_RSP ||
        tamanio_respuesta != tamanio ||
        header_respuesta.payload_size != sizeof(uint32_t) + tamanio) {

        manejar_desconexion_memory_stick(stick->socket);
        pthread_mutex_unlock(&stick->mutex_socket);

        log_error(logger,"Respuesta de lectura inválida del Memory Stick");

        return false;
    }

    bool lectura_exitosa = recibir_todo(stick->socket,destino,tamanio);

    if (!lectura_exitosa) {
        manejar_desconexion_memory_stick(stick->socket);
    }

    pthread_mutex_unlock(&stick->mutex_socket);

    if (!lectura_exitosa) {
        log_error(logger,"No se pudieron recibir los bytes del Memory Stick");

        return false;
    }

    return true;
}


// envia un pedido de escritura al Memory Stick.
// Protocolo enviado:
// OPCODE_KM_MS_WRITE
// payload_size
// direccion_local
// tamanio
// bytes
//
// Respuesta esperada:
// OPCODE_ACK
// payload_size = 0
bool escribir_en_memory_stick(t_memory_stick* stick,uint32_t direccion_local,uint32_t tamanio,const void* datos) {
    t_header header = {
        .opcode = OPCODE_KM_MS_WRITE,
        .payload_size = sizeof(uint32_t) * 2 + tamanio
    };

    t_header header_respuesta;

    pthread_mutex_lock(&stick->mutex_socket);

    if (!memory_stick_disponible(stick)) {
        pthread_mutex_unlock(&stick->mutex_socket);
        return false;
    }

    bool envio_exitoso = enviar_todo(stick->socket,&header,sizeof(header)) &&
        enviar_todo(stick->socket,&direccion_local,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,&tamanio,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,datos,tamanio);

    if (!envio_exitoso) {
        manejar_desconexion_memory_stick(stick->socket);
        pthread_mutex_unlock(&stick->mutex_socket);

        log_error(logger,"No se pudo enviar la escritura al Memory Stick");

        return false;
    }

    bool respuesta_recibida =
        recibir_todo(stick->socket,&header_respuesta,sizeof(header_respuesta));

    if (!respuesta_recibida ||
        header_respuesta.opcode != OPCODE_ACK ||
        header_respuesta.payload_size != 0) {

        manejar_desconexion_memory_stick(stick->socket);
        pthread_mutex_unlock(&stick->mutex_socket);

        log_error(logger,"Respuesta de escritura inválida del Memory Stick");

        return false;
    }

    pthread_mutex_unlock(&stick->mutex_socket);

    return true;
}

// lee una region de la memoria fisica global
// si atraviesa mas de un Memory Stick, divide la operacion
void* leer_memoria_global(uint32_t direccion_global,uint32_t tamanio) {
    if (tamanio == 0 ||
        direccion_global >= tamanio_memoria_total ||
        tamanio > tamanio_memoria_total - direccion_global) {

        log_error(logger,"Lectura global fuera de rango. Dirección: %u - Tamaño: %u",
            direccion_global,tamanio);

        return NULL;
    }

    void* buffer = malloc(tamanio);

    if (buffer == NULL) {
        log_error(logger,"No se pudo reservar el buffer de lectura global");

        return NULL;
    }

    uint32_t direccion_actual = direccion_global;
    uint32_t bytes_pendientes = tamanio;
    uint32_t desplazamiento_buffer = 0;

    while (bytes_pendientes > 0) {
        t_memory_stick* stick =
            buscar_memory_stick(direccion_actual);

        if (stick == NULL) {
            log_error(logger,"No existe un Memory Stick para la dirección global %u",direccion_actual);

            free(buffer);
            return NULL;
        }

        uint32_t direccion_local =  direccion_actual - stick->base_global;

        uint32_t disponibles_en_stick = stick->tamanio - direccion_local;

        uint32_t cantidad = bytes_pendientes < disponibles_en_stick ? bytes_pendientes : disponibles_en_stick;

        if (!leer_desde_memory_stick(stick,direccion_local,cantidad,(char*) buffer + desplazamiento_buffer)) {

            free(buffer);
            return NULL;
        }

        direccion_actual += cantidad;
        desplazamiento_buffer += cantidad;
        bytes_pendientes -= cantidad;
    }

    return buffer;
}

// escribe una region de la memoria fisica global
// si atraviesa mas de un Memory Stick, divide la operacion
bool escribir_memoria_global(uint32_t direccion_global,const void* datos,uint32_t tamanio) {
    if (datos == NULL ||
        tamanio == 0 ||
        direccion_global >= tamanio_memoria_total ||
        tamanio > tamanio_memoria_total - direccion_global) {

        log_error(logger,"Escritura global fuera de rango. Dirección: %u - Tamaño: %u",direccion_global,tamanio);

        return false;
    }

    uint32_t direccion_actual = direccion_global;
    uint32_t bytes_pendientes = tamanio;
    uint32_t desplazamiento_buffer = 0;

    while (bytes_pendientes > 0) {
        t_memory_stick* stick =
            buscar_memory_stick(direccion_actual);

        if (stick == NULL) {
            log_error(logger,"No existe un Memory Stick para la dirección global %u",direccion_actual);

            return false;
        }

        uint32_t direccion_local = direccion_actual - stick->base_global;

        uint32_t disponibles_en_stick = stick->tamanio - direccion_local;

        uint32_t cantidad = bytes_pendientes < disponibles_en_stick ? bytes_pendientes : disponibles_en_stick;

        if (!escribir_en_memory_stick(stick, direccion_local, cantidad, (const char*) datos + desplazamiento_buffer)) {

            return false;
        }

        direccion_actual += cantidad;
        desplazamiento_buffer += cantidad;
        bytes_pendientes -= cantidad;
    }

    return true;
}

// lee todos los bytes desde la base anterior y luego los escribe
// desde la nueva base
bool mover_memoria_fisica(uint32_t base_origen,uint32_t base_destino,uint32_t tamanio) {
    if (base_origen == base_destino) {
        return true;
    }

    void* datos = leer_memoria_global(base_origen,tamanio);

    if (datos == NULL) {
        return false;
    }

    bool escritura_exitosa = escribir_memoria_global(base_destino,datos,tamanio);

    free(datos);

    return escritura_exitosa;
}


// mueve fisicamente el segmento y actualiza su base
// solamente si el movimiento fue exitoso
bool mover_segmento(t_segmento* segmento,uint32_t nueva_base){
    if (segmento->base == nueva_base) {
        return true;
    }

    uint32_t base_anterior = segmento->base;

    bool resultado = mover_memoria_fisica(base_anterior,nueva_base,segmento->tamanio);

    if (!resultado) {
        log_error(logger,"No se pudo mover el segmento %d de la base %u a la base %u",
            segmento->id_segmento,
            base_anterior,
            nueva_base
        );

        return false;
    }

    segmento->base = nueva_base;

    return true;
}

// elimina todos los huecos anteriores y crea un unico hueco
// desde la primera posicion libre hasta el final de la memoria
void actualizar_huecos_post_compactacion(uint32_t primera_base_libre) {
    list_clean_and_destroy_elements(huecos_libres,free);

    if (primera_base_libre >= tamanio_memoria_total) {
        return;
    }

    t_hueco* hueco_final = malloc(sizeof(t_hueco));

    if (hueco_final == NULL) {
        log_error(logger,"No se pudo crear el hueco posterior a la compactación"
        );

        return;
    }

    hueco_final->base = primera_base_libre;
    hueco_final->tamanio = tamanio_memoria_total - primera_base_libre;

    list_add(huecos_libres,hueco_final);
}


// compacta todos los segmentos hacia el principio de la memoria
bool compactar_memoria(void) {
    log_info(logger, "## Inicio de compactación");

    pthread_mutex_lock(&mutex_operaciones_memoria);
    pthread_mutex_lock(&mutex_procesos);
    pthread_mutex_lock(&mutex_huecos);

    t_list* segmentos = obtener_todos_los_segmentos();

    if (segmentos == NULL) {
        pthread_mutex_unlock(&mutex_huecos);
        pthread_mutex_unlock(&mutex_procesos);
        pthread_mutex_unlock(&mutex_operaciones_memoria);

        log_error(logger, "No se pudo crear la lista auxiliar de segmentos");

        return false;
    }

    list_sort(segmentos,segmento_tiene_menor_base);

    uint32_t proxima_base_libre = 0;
    bool compactacion_exitosa = true;

    for (int i = 0; i < list_size(segmentos); i++) {
        t_segmento* segmento = list_get(segmentos, i);

        if (!mover_segmento(segmento,proxima_base_libre)) {

            compactacion_exitosa = false;
            break;
        }

        proxima_base_libre += segmento->tamanio;
    }

    if (compactacion_exitosa) {
        actualizar_huecos_post_compactacion(proxima_base_libre);

        /*
         * El mutex permanece tomado durante el retardo porque
         * la compactación todavía no se considera finalizada.
         */
        usleep(config_kernel_memory.compaction_delay * 1000);
    }

    /*
     * La lista es auxiliar, por eso no se destruyen los elementos.
     * Los segmentos siguen perteneciendo a los procesos.
     */
    list_destroy(segmentos);

    pthread_mutex_unlock(&mutex_huecos);
    pthread_mutex_unlock(&mutex_procesos);
    pthread_mutex_unlock(&mutex_operaciones_memoria);

    if (!compactacion_exitosa) {
        log_error(logger,"La compactación no pudo completarse");

        return false;
    }

    log_info(logger, "## Fin de compactación");

    return true;
}

// LECTURA Y ESCRITURA DE DATOS

bool traducir_direccion_logica(int pid,uint32_t direccion_logica,uint32_t tamanio,uint32_t* direccion_fisica) {
    if (tamanio == 0) {
        return false;
    }

    uint32_t numero_segmento = direccion_logica / config_kernel_memory.segment_max_size;

    uint32_t desplazamiento = direccion_logica % config_kernel_memory.segment_max_size;

    pthread_mutex_lock(&mutex_procesos);

    t_proceso_memoria* proceso = buscar_proceso_por_pid(pid);

    if (proceso == NULL) {
        pthread_mutex_unlock(&mutex_procesos);

        log_error(logger,"No existe el proceso PID %d",pid);

        return false;
    }

    t_segmento* segmento = buscar_segmento_por_id(proceso,(int) numero_segmento);

    if (segmento == NULL) {
        pthread_mutex_unlock(&mutex_procesos);

        log_error(logger,"PID %d - No existe el segmento %u",pid,numero_segmento);

        return false;
    }

    //verificamos que no se pase del limite
    if (desplazamiento > segmento->tamanio || tamanio > segmento->tamanio - desplazamiento) {

        pthread_mutex_unlock(&mutex_procesos);

        log_error(logger,"PID %d - Acceso fuera de límite en segmento %u",pid,numero_segmento);

        return false;
    }

    *direccion_fisica = segmento->base + desplazamiento;

    pthread_mutex_unlock(&mutex_procesos);

    return true;
}

void atender_lectura_datos(const void* payload, uint32_t payload_size, int socket) {
    int32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;

    if (payload == NULL ||
        payload_size != sizeof(pid) + sizeof(direccion_logica) + sizeof(tamanio)) {

        log_error(logger,"No se pudieron recibir los datos de lectura");
        enviar_al_scheduler(OPCODE_READ_MEMORY_RSP, NULL, 0);
        return;
    }

    const uint8_t* bytes = payload;
    memcpy(&pid, bytes, sizeof(pid));
    memcpy(&direccion_logica, bytes + sizeof(pid), sizeof(direccion_logica));
    memcpy(
        &tamanio,
        bytes + sizeof(pid) + sizeof(direccion_logica),
        sizeof(tamanio));

    pthread_mutex_lock(&mutex_operaciones_memoria);

    uint32_t direccion_fisica;

    bool traduccion_exitosa = traducir_direccion_logica(pid,direccion_logica,tamanio,&direccion_fisica);

    if (!traduccion_exitosa) {
        pthread_mutex_unlock(&mutex_operaciones_memoria);
        enviar_al_scheduler(OPCODE_READ_MEMORY_RSP, NULL, 0);
        return;
    }

    void* datos = leer_memoria_global(direccion_fisica,tamanio);

    pthread_mutex_unlock(&mutex_operaciones_memoria);

    if (datos == NULL) {
        enviar_al_scheduler(OPCODE_READ_MEMORY_RSP, NULL, 0);
        return;
    }

    if (tamanio > UINT32_MAX - sizeof(uint32_t)) {
        log_error(logger, "La lectura es demasiado grande para serializarla");
        free(datos);
        return;
    }

    uint32_t tamanio_respuesta = sizeof(uint32_t) + tamanio;
    void* respuesta = malloc(tamanio_respuesta);

    if (respuesta == NULL) {
        log_error(logger, "No se pudo reservar la respuesta de lectura");
        free(datos);
        enviar_al_scheduler(OPCODE_READ_MEMORY_RSP, NULL, 0);
        return;
    }

    memcpy(respuesta, &tamanio, sizeof(tamanio));
    memcpy((uint8_t*) respuesta + sizeof(tamanio), datos, tamanio);

    if (!enviar_al_scheduler(
            OPCODE_READ_MEMORY_RSP,
            respuesta,
            tamanio_respuesta)) {
        log_error(logger, "No se pudo enviar la respuesta de lectura");
    }

    log_info(logger,"## PID: %d - Lectura - Dir. Física: %u - Tamaño: %u",
        pid,
        direccion_fisica,
        tamanio
    );

    free(respuesta);
    free(datos);
}

void atender_escritura_datos(const void* payload, uint32_t payload_size, int socket) {
    (void) socket;
    int32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;

    const uint32_t tamanio_metadatos =
        sizeof(pid) + sizeof(direccion_logica) + sizeof(tamanio);

    if (payload == NULL || payload_size < tamanio_metadatos) {

        log_error(logger,"No se pudieron recibir los datos de escritura");
        enviar_al_scheduler(OPCODE_ACK, NULL, 0);
        return;
    }

    const uint8_t* bytes = payload;
    memcpy(&pid, bytes, sizeof(pid));
    memcpy(&direccion_logica, bytes + sizeof(pid), sizeof(direccion_logica));
    memcpy(
        &tamanio,
        bytes + sizeof(pid) + sizeof(direccion_logica),
        sizeof(tamanio));

    if (tamanio == 0 || tamanio != payload_size - tamanio_metadatos) {
        log_error(logger,"Tamaño inválido para los bytes de escritura");
        enviar_al_scheduler(OPCODE_ACK, NULL, 0);
        return;
    }

    const void* datos = bytes + tamanio_metadatos;

    pthread_mutex_lock(&mutex_operaciones_memoria);

    uint32_t direccion_fisica;

    bool traduccion_exitosa = traducir_direccion_logica(pid,direccion_logica,tamanio,&direccion_fisica);

    bool escritura_exitosa = false;

    if (traduccion_exitosa) {
        escritura_exitosa = escribir_memoria_global(direccion_fisica,datos,tamanio);
    }

    pthread_mutex_unlock(&mutex_operaciones_memoria);

    if (escritura_exitosa) {
        log_info(logger,"## PID: %d - Escritura - Dir. Física: %u - Tamaño: %u",
            pid,
            direccion_fisica,
            tamanio
        );
    }

    enviar_al_scheduler(OPCODE_ACK, NULL, 0);
}

// ---- SUSPENCION DE PROCESO ----

void atender_suspension_proceso(const void* payload, uint32_t payload_size, int socket) {
    (void) socket;
    uint32_t pid;

    if (payload == NULL || payload_size != sizeof(pid)) {
        log_error(logger,"Tamaño inválido para suspender proceso: %u",payload_size);
        enviar_al_scheduler(OPCODE_ACK, NULL, 0);
        return;
    }

    memcpy(&pid, payload, sizeof(pid));

    t_resultado_proceso resultado = suspender_proceso((int) pid);

    if (resultado != PROCESO_SUSPENDIDO) {
        log_error(logger,"No se pudo suspender el proceso %u",pid);
        enviar_al_scheduler(OPCODE_ACK, NULL, 0);
        return;
    }

    enviar_al_scheduler(OPCODE_ACK, NULL, 0);
}

// Envia el proceso ENTERO a SWAP en un solo mensaje (protocolo per-proceso, doc KM-SWAP):
// OP_SWAP_SUSPEND { pid, tamanio, datos } -> OP_SWAP_SUSPEND_ACK { pid, exito }.
// SWAP administra los bloques (First-Fit); KM ya no maneja numeros de bloque.
bool enviar_proceso_a_swap(uint32_t pid, const void* datos, uint32_t tamanio) {
    enum { OP_SWAP_SUSPEND = 0x0601, OP_SWAP_SUSPEND_ACK = 0x0602 };

    if (swap_conexion_fd < 0 || datos == NULL || tamanio == 0) {
        return false;
    }

    uint32_t payload_size = sizeof(uint32_t) * 2 + tamanio;   // pid + tamanio + datos
    void* payload = malloc(payload_size);
    if (payload == NULL) return false;

    memcpy(payload, &pid, sizeof(uint32_t));
    memcpy((char*)payload + sizeof(uint32_t), &tamanio, sizeof(uint32_t));
    memcpy((char*)payload + sizeof(uint32_t) * 2, datos, tamanio);

    t_header header = { .opcode = OP_SWAP_SUSPEND, .payload_size = payload_size };
    t_header resp;
    uint8_t buf[sizeof(uint32_t) + sizeof(uint8_t)];
    uint32_t pid_resp = 0;
    uint8_t  exito    = 0;
    bool     ok       = false;

    pthread_mutex_lock(&mutex_comunicacion_swap);

    if (swap_conexion_fd >= 0 &&
        enviar_todo(swap_conexion_fd, &header, sizeof(header)) &&
        enviar_todo(swap_conexion_fd, payload, payload_size) &&
        recibir_todo(swap_conexion_fd, &resp, sizeof(resp)) &&
        resp.opcode == OP_SWAP_SUSPEND_ACK &&
        resp.payload_size == sizeof(buf) &&
        recibir_todo(swap_conexion_fd, buf, sizeof(buf))) {

        memcpy(&pid_resp, buf, sizeof(pid_resp));
        memcpy(&exito, buf + sizeof(pid_resp), sizeof(exito));
        ok = (pid_resp == pid && exito == 1);
    }

    pthread_mutex_unlock(&mutex_comunicacion_swap);
    free(payload);

    if (!ok) {
        log_warning(logger, "SWAP: no se pudo suspender el PID %u (respuesta inválida o rechazo)", pid);
    }
    return ok;
}

t_resultado_proceso suspender_proceso(int pid) {
    t_proceso_memoria* proceso = buscar_proceso_por_pid(pid);
    if (proceso == NULL || proceso->contexto == NULL) {
        log_error(logger, "SUSPEND: PID %d no encontrado o sin contexto", pid);
        return PROCESO_DES_SUSPENDIDO;
    }

    t_list* segmentos = proceso->contexto->tabla_segmentos;

    // 1. Tamaño total del proceso (suma de todos los segmentos)
    uint32_t total = 0;
    for (int i = 0; i < list_size(segmentos); i++) {
        total += ((t_segmento*) list_get(segmentos, i))->tamanio;
    }

    // 2. Juntar los datos de todos los segmentos en un buffer contiguo y guardar
    //    la metadata {id, tamanio} (en orden) para reconstruir en la des-suspensión.
    void* datos = (total > 0) ? malloc(total) : NULL;
    uint32_t offset = 0;
    t_list* tabla_suspendida = list_create();

    for (int i = 0; i < list_size(segmentos); i++) {
        t_segmento* seg = list_get(segmentos, i);

        if (seg->tamanio > 0) {
            void* d = leer_memoria_global(seg->base, seg->tamanio);
            if (d == NULL) {
                free(datos);
                list_destroy_and_destroy_elements(tabla_suspendida, free);
                return PROCESO_DES_SUSPENDIDO;
            }
            memcpy((char*)datos + offset, d, seg->tamanio);
            offset += seg->tamanio;
            free(d);
        }

        t_segmento_suspendido* susp = malloc(sizeof(t_segmento_suspendido));
        susp->id_segmento = seg->id_segmento;
        susp->tamanio     = seg->tamanio;
        susp->bloques_swap_asignados = NULL;   // SWAP administra los bloques ahora
        list_add(tabla_suspendida, susp);

        liberar_segmento_fisico(seg);
    }

    // 3. Mandar el proceso ENTERO a SWAP en un solo mensaje (per-proceso)
    if (total > 0) {
        bool ok = enviar_proceso_a_swap((uint32_t) pid, datos, total);
        free(datos);
        if (!ok) {
            list_destroy_and_destroy_elements(tabla_suspendida, free);
            return PROCESO_DES_SUSPENDIDO;
        }
    }

    // 4. Reemplazar la tabla de segmentos por la suspendida (solo metadata)
    list_destroy_and_destroy_elements(segmentos, free);
    proceso->contexto->tabla_segmentos = tabla_suspendida;
    proceso->suspendido = true;
    return PROCESO_SUSPENDIDO;
}

void inicializar_bitmap_swap(uint32_t tamano_total_swap, uint32_t tamanio_bloque_swap) {
    cantidad_total_bloques_swap = tamano_total_swap / tamanio_bloque_swap;
    
    // Calculamos cuántos bytes de memoria necesitamos para representar esos bits
    // dividido 8 para pasarlo a bytes. Redondeamos para arriba
    size_t bytes_necesarios = ceil((double)cantidad_total_bloques_swap / 8.0);
    
    // Reservamos la memoria y la inicializamos en 0 (calloc llena de ceros). 
    // Un 0 (cero) significará que el bloque está LIBRE.
    bitmap_buffer = calloc(1, bytes_necesarios);
    
    // Creamos el t_bitarray de las commons. 
    // LSB_FIRST (Least Significant Bit First) es el modo estándar recomendado.
    bitmap_swap = bitarray_create_with_mode(bitmap_buffer, bytes_necesarios, LSB_FIRST);
}

int buscar_y_ocupar_bloque_libre_en_bitmap() {
    for (int i = 0; i < cantidad_total_bloques_swap; i++) {
        // Consultamos si el bit está en 0 (libre)
        if (bitarray_test_bit(bitmap_swap, i) == false) {
            // Lo marco como ocupado (en 1)
            bitarray_set_bit(bitmap_swap, i);
            return i; // Devolvemos el índice del bloque libre
        }
    }
    return -1; // Retorna -1 si el SWAP está lleno
}

void liberar_bloque_swap(int indice_bloque) {
    if (indice_bloque >= 0 && indice_bloque < cantidad_total_bloques_swap) {
        // Ponemos el bit nuevamente en 0
        bitarray_clean_bit(bitmap_swap, indice_bloque);
    }
}

void destruir_bitmap_swap() {
    bitarray_destroy(bitmap_swap);
    free(bitmap_buffer);
}
// ---- FIN SUSPENCION PROCESO ----

// ---- DES-SUSPENSION DE PROCESOS ----

void liberar_bloque_en_bitmap(int nro_bloque);

void liberar_bloques_swap_segmento(t_segmento_suspendido* segmento) {
    // SWAP administra los bloques per-proceso: esta lista queda en NULL.
    // list_size(NULL) desreferencia NULL -> segfault.
    if (segmento == NULL || segmento->bloques_swap_asignados == NULL) {
        return;
    }

    for (int i = 0; i < list_size(segmento->bloques_swap_asignados); i++) {
        int nro_bloque =
            (int)(intptr_t) list_get(segmento->bloques_swap_asignados, i);

        liberar_bloque_en_bitmap(nro_bloque);
    }
}

void destruir_segmento_suspendido(void* elemento) {
    t_segmento_suspendido* segmento = elemento;

    // bloques_swap_asignados queda en NULL (SWAP administra los bloques).
    // list_destroy(NULL) desreferencia NULL -> segfault.
    if (segmento->bloques_swap_asignados != NULL) {
        list_destroy(segmento->bloques_swap_asignados);
    }
    free(segmento);
}

void atender_desuspension_proceso(const void* payload, uint32_t payload_size, int socket) {
    (void) socket;
    uint32_t pid;

    if (payload == NULL || payload_size != sizeof(pid)) {
        log_error(logger,"Tamaño inválido para desuspender proceso: %u",payload_size);
        return;
    }

    memcpy(&pid, payload, sizeof(pid));

    t_resultado_proceso resultado = des_suspender_proceso((int) pid);

    t_dessuspender_resultado respuesta = {
        .pid = pid,
        .exito =
            resultado == PROCESO_DES_SUSPENDIDO
    };

    if (!enviar_al_scheduler(OPCODE_UNSUSPEND_RESULT,&respuesta,sizeof(respuesta))) {
        log_error(logger,"No se pudo enviar el resultado de desuspensión del proceso %u",pid);
    }
}

t_resultado_proceso des_suspender_proceso(int pid) {
    t_proceso_memoria* proceso = buscar_proceso_por_pid(pid);
    if (proceso == NULL || proceso->contexto == NULL) {
        log_error(logger, "UNSUSPEND: PID %d no encontrado o sin contexto", pid);
        return PROCESO_SUSPENDIDO;
    }

    t_list* tabla_suspendida = proceso->contexto->tabla_segmentos;

    // Tamaño total esperado (suma de la metadata guardada al suspender)
    uint32_t total_esperado = 0;
    for (int i = 0; i < list_size(tabla_suspendida); i++) {
        total_esperado += ((t_segmento_suspendido*) list_get(tabla_suspendida, i))->tamanio;
    }

    // 1. Traer TODO el proceso de SWAP en un solo pedido (per-proceso).
    //    leer_bloque_de_swap ya manda OP_SWAP_UNSUSPEND {pid} y devuelve todos los datos.
    void* datos = NULL;
    uint32_t tamanio_recuperado = 0;
    if (total_esperado > 0) {
        datos = leer_bloque_de_swap(pid, &tamanio_recuperado);
        if (datos == NULL) {
            return PROCESO_SUSPENDIDO;
        }
    }

    // 2. Reconstruir cada segmento en memoria con su porción de los datos (mismo orden).
    t_list* tabla_restaurada = list_create();
    uint32_t offset = 0;

    for (int i = 0; i < list_size(tabla_suspendida); i++) {
        t_segmento_suspendido* susp = list_get(tabla_suspendida, i);

        // El Scheduler solo des-suspende si validó que hay espacio sin compactar.
        t_hueco* hueco = seleccionar_hueco(susp->tamanio);

        // Si igual no hay un hueco que entre (fragmentación), no desreferenciar NULL.
        if (hueco == NULL) {
            log_error(logger,
                "UNSUSPEND: PID %d - No hay hueco para el segmento %d (tamaño %u)",
                pid, susp->id_segmento, susp->tamanio);
            if (datos != NULL) free(datos);
            list_destroy_and_destroy_elements(tabla_restaurada, free);
            return PROCESO_SUSPENDIDO;
        }

        t_segmento* nuevo = malloc(sizeof(t_segmento));
        nuevo->id_segmento = susp->id_segmento;
        nuevo->tamanio     = susp->tamanio;
        nuevo->base        = hueco->base;
        actualizar_espacio_hueco(hueco, susp->tamanio);

        if (susp->tamanio > 0) {
            escribir_memoria_global(nuevo->base, (char*)datos + offset, susp->tamanio);
            offset += susp->tamanio;
        }

        list_add(tabla_restaurada, nuevo);

        if (susp->bloques_swap_asignados != NULL) {
            list_destroy(susp->bloques_swap_asignados);
        }
        free(susp);
    }

    if (datos != NULL) free(datos);

    // 3. El proceso ya está de vuelta en memoria: liberar sus bloques en SWAP.
    if (total_esperado > 0) {
        liberar_proceso_en_swap((uint32_t) pid);
    }

    list_destroy(tabla_suspendida);
    proceso->contexto->tabla_segmentos = tabla_restaurada;
    proceso->suspendido = false;
    return PROCESO_DES_SUSPENDIDO;
}

bool escribir_bloque_en_swap(
    uint32_t numero_bloque,
    const void* datos,
    uint32_t tamanio
) {
    if (datos == NULL ||
        tamanio == 0 ||
        tamanio != tamanio_bloque_swap ||
        tamanio > UINT32_MAX - sizeof(t_swap_escribir)) {

        return false;
    }

    uint32_t payload_size = sizeof(t_swap_escribir) + tamanio;
    t_swap_escribir* payload = malloc(payload_size);

    if (payload == NULL) {
        return false;
    }

    payload->numero_bloque = numero_bloque;
    payload->tamanio = tamanio;
    memcpy(payload->datos, datos, tamanio);

    t_header header = {
        .opcode = OP_SWAP_SUSPEND,
        .payload_size = payload_size
    };
    t_header respuesta_header;
    uint8_t payload_respuesta[sizeof(uint32_t) + sizeof(uint8_t)];
    uint32_t pid_respuesta;
    uint8_t exito;
    bool respuesta_valida = false;

    pthread_mutex_lock(&mutex_comunicacion_swap);

    if (swap_conexion_fd < 0 ||
        !enviar_todo(swap_conexion_fd, &header, sizeof(header)) ||
        !enviar_todo(swap_conexion_fd, payload, payload_size)) {

        log_error(logger, "Error al enviar la suspensión a SWAP");
        goto finalizar_escritura_swap;
    }

    if (!recibir_todo(
            swap_conexion_fd,
            &respuesta_header,
            sizeof(respuesta_header))) {

        log_error(logger, "Error al recibir el header de OP_SWAP_SUSPEND_ACK");
        goto finalizar_escritura_swap;
    }

    if (respuesta_header.opcode != OP_SWAP_SUSPEND_ACK ||
        respuesta_header.payload_size != sizeof(payload_respuesta)) {

        log_error(logger,
            "Respuesta inválida de SWAP: opcode=0x%04X payload_size=%u",
            respuesta_header.opcode,
            respuesta_header.payload_size);
        goto finalizar_escritura_swap;
    }

    if (!recibir_todo(
            swap_conexion_fd,
            payload_respuesta,
            sizeof(payload_respuesta))) {

        log_error(logger, "Error al recibir el payload de OP_SWAP_SUSPEND_ACK");
        goto finalizar_escritura_swap;
    }

    memcpy(&pid_respuesta, payload_respuesta, sizeof(pid_respuesta));
    memcpy(
        &exito,
        payload_respuesta + sizeof(pid_respuesta),
        sizeof(exito));

    if (pid_respuesta != numero_bloque || (exito != 0 && exito != 1)) {
        log_error(logger,
            "Payload inválido de OP_SWAP_SUSPEND_ACK: pid=%u exito=%u",
            pid_respuesta,
            exito);
        goto finalizar_escritura_swap;
    }

    if (exito == 0) {
        log_warning(logger, "SWAP rechazó la suspensión del PID %u", numero_bloque);
        goto finalizar_escritura_swap;
    }

    respuesta_valida = true;

finalizar_escritura_swap:
    pthread_mutex_unlock(&mutex_comunicacion_swap);
    free(payload);

    return respuesta_valida;
}

void* leer_bloque_de_swap(int pid, uint32_t* tamanio_recuperado) {
    enum {
        OP_SWAP_UNSUSPEND = 0x0603,
        OP_SWAP_UNSUSPEND_RESULT = 0x0604,
        TAMANIO_METADATA_UNSUSPEND = sizeof(uint32_t) + sizeof(uint8_t) + sizeof(uint32_t)
    };

    typedef struct {
        uint32_t pid;
    } __attribute__((packed)) t_unsuspend_request;

    const uint32_t max_payload_size = 64U * 1024U * 1024U;
    void* payload = NULL;
    void* datos_recuperados = NULL;

    if (tamanio_recuperado == NULL) {
        return NULL;
    }

    *tamanio_recuperado = 0;

    if (swap_conexion_fd < 0 || pid <= 0) {
        return NULL;
    }

    t_unsuspend_request request = {
        .pid = (uint32_t)pid
    };

    pthread_mutex_lock(&mutex_comunicacion_swap);

    if (swap_conexion_fd < 0 ||
        !enviar_mensaje(
            swap_conexion_fd,
            OP_SWAP_UNSUSPEND,
            &request,
            sizeof(request))) {

        log_error(logger, "Error al solicitar la desuspensión del PID %d a SWAP", pid);
        goto finalizar;
    }

    t_header header;

    if (!recibir_todo(swap_conexion_fd, &header, sizeof(header))) {
        log_error(logger, "Error al recibir la respuesta de desuspensión del PID %d desde SWAP", pid);
        goto finalizar;
    }

    if (header.opcode != OP_SWAP_UNSUSPEND_RESULT ||
        header.payload_size < TAMANIO_METADATA_UNSUSPEND ||
        header.payload_size > max_payload_size) {

        log_error(logger,
            "Respuesta de desuspensión inválida para PID %d: opcode=0x%04X payload_size=%u",
            pid,
            header.opcode,
            header.payload_size);
        goto finalizar;
    }

    payload = malloc(header.payload_size);

    if (payload == NULL) {
        log_error(logger, "No se pudo reservar el payload de desuspensión del PID %d", pid);
        goto finalizar;
    }

    if (!recibir_todo(swap_conexion_fd, payload, header.payload_size)) {
        log_error(logger, "No se pudo recibir el payload de desuspensión del PID %d", pid);
        goto finalizar;
    }

    uint32_t pid_respuesta;
    uint8_t exito;
    uint32_t tamanio;
    uint8_t* bytes_payload = payload;

    memcpy(&pid_respuesta, bytes_payload, sizeof(pid_respuesta));
    memcpy(&exito, bytes_payload + sizeof(pid_respuesta), sizeof(exito));
    memcpy(
        &tamanio,
        bytes_payload + sizeof(pid_respuesta) + sizeof(exito),
        sizeof(tamanio));

    if (pid_respuesta != (uint32_t)pid || (exito != 0 && exito != 1)) {
        log_error(logger, "Contenido inválido en la respuesta de desuspensión del PID %d", pid);
        goto finalizar;
    }

    if (exito == 0) {
        if (tamanio != 0 || header.payload_size != TAMANIO_METADATA_UNSUSPEND) {
            log_error(logger, "Respuesta negativa inválida de desuspensión para PID %d", pid);
            goto finalizar;
        }

        log_warning(logger, "SWAP no encontró el PID %d para desuspender", pid);
        goto finalizar;
    }

    if (tamanio == 0 ||
        tamanio > UINT32_MAX - TAMANIO_METADATA_UNSUSPEND ||
        header.payload_size != TAMANIO_METADATA_UNSUSPEND + tamanio) {

        log_error(logger, "Tamaño inválido en la respuesta de desuspensión del PID %d", pid);
        goto finalizar;
    }

    datos_recuperados = malloc(tamanio);

    if (datos_recuperados == NULL) {
        log_error(logger, "No se pudo reservar el buffer recuperado del PID %d", pid);
        goto finalizar;
    }

    memcpy(datos_recuperados, bytes_payload + TAMANIO_METADATA_UNSUSPEND, tamanio);
    *tamanio_recuperado = tamanio;

finalizar:
    free(payload);
    pthread_mutex_unlock(&mutex_comunicacion_swap);
    return datos_recuperados;
}

bool liberar_proceso_en_swap(uint32_t pid) {
    if (pid == 0 || swap_conexion_fd < 0) {
        log_error(logger, "No se puede liberar el PID %u en SWAP: conexión o PID inválido", pid);
        return false;
    }

    t_free_request request = {
        .pid = pid
    };
    uint8_t payload[sizeof(t_free_ack)];
    bool resultado = false;

    pthread_mutex_lock(&mutex_comunicacion_swap);

    if (swap_conexion_fd < 0 ||
        !enviar_mensaje(
            swap_conexion_fd,
            OP_SWAP_FREE,
            &request,
            sizeof(request))) {

        log_error(logger, "Error de red al enviar OP_SWAP_FREE para el PID %u", pid);
        goto finalizar_free;
    }

    t_header header;

    if (!recibir_todo(swap_conexion_fd, &header, sizeof(header))) {
        log_error(logger, "Error de red al recibir OP_SWAP_FREE_ACK para el PID %u", pid);
        goto finalizar_free;
    }

    if (header.payload_size != sizeof(t_free_ack)) {
        log_error(logger,
            "Payload incorrecto en OP_SWAP_FREE_ACK para PID %u: %u bytes",
            pid,
            header.payload_size);
        goto finalizar_free;
    }

    if (!recibir_todo(swap_conexion_fd, payload, sizeof(payload))) {
        log_error(logger, "Error de red al recibir el payload de OP_SWAP_FREE_ACK para el PID %u", pid);
        goto finalizar_free;
    }

    if (header.opcode != OP_SWAP_FREE_ACK) {
        log_error(logger,
            "Opcode incorrecto al liberar PID %u en SWAP: 0x%04X",
            pid,
            header.opcode);
        goto finalizar_free;
    }

    uint32_t pid_respuesta;
    uint8_t exito;

    memcpy(&pid_respuesta, payload, sizeof(pid_respuesta));
    memcpy(&exito, payload + sizeof(pid_respuesta), sizeof(exito));

    if (pid_respuesta != pid) {
        log_error(logger,
            "PID distinto en OP_SWAP_FREE_ACK: esperado=%u recibido=%u",
            pid,
            pid_respuesta);
        goto finalizar_free;
    }

    if (exito != 0 && exito != 1) {
        log_error(logger, "Valor de exito inválido en OP_SWAP_FREE_ACK para PID %u: %u", pid, exito);
        goto finalizar_free;
    }

    if (exito == 0) {
        log_warning(logger, "SWAP no encontró bloques asociados al PID %u", pid);
        goto finalizar_free;
    }

    log_info(logger, "SWAP liberó los bloques asociados al PID %u", pid);
    resultado = true;

finalizar_free:
    pthread_mutex_unlock(&mutex_comunicacion_swap);
    return resultado;
}

void liberar_bloque_en_bitmap(int nro_bloque) {
    // Bloqueamos el semáforo antes de tocar la estructura compartida
    pthread_mutex_lock(&mutex_bitmap_swap);
    
    // Usamos la función de las commons para poner el bit en 0 (libre)
    bitarray_clean_bit(bitmap_swap, nro_bloque);
    
    // 3. Liberamos el semáforo para que otros hilos puedan operar
    pthread_mutex_unlock(&mutex_bitmap_swap);
    
    // Logueamos la acción
    log_info(logger, "Bloque %d liberado en el Bitmap de SWAP", nro_bloque);
}

// ---- FIN DES-SUSPENSION DE PROCESOS ----


// ---- FINALIZACION DE PROCESOS ----

void atender_finalizacion_proceso(const void* payload, uint32_t payload_size, int socket) {
    (void) socket;

    uint32_t pid;

    if (payload == NULL || payload_size != sizeof(pid)) {
        log_error(logger,"Tamaño inválido para finalizar proceso: %u",payload_size);
        return;
    }

    memcpy(&pid, payload, sizeof(pid));

    finalizar_proceso_memoria((int) pid);
}

void finalizar_proceso_memoria(int pid) {
    t_proceso_memoria* proceso = NULL;

    pthread_mutex_lock(&mutex_procesos);

    for (int i = 0; i < list_size(procesos); i++) {
        t_proceso_memoria* proceso_actual = list_get(procesos, i);

        if (proceso_actual->pid == pid) {
            proceso = list_remove(procesos, i);
            break;
        }
    }

    pthread_mutex_unlock(&mutex_procesos);
    
    if (proceso == NULL) {
        log_error(logger, "Se intentó finalizar el proceso %d, pero no existe en memoria.", pid);
        return;
    }

    if (proceso->suspendido && !liberar_proceso_en_swap((uint32_t)pid)) {
        log_warning(logger,
            "La limpieza local del PID %d continuará aunque SWAP no haya liberado bloques",
            pid);
    }

    // 2. Liberamos la tabla de segmentos y el espacio físico llamando a la nueva función
    liberar_segmentos_proceso(proceso);

    // Liberamos la lista de instrucciones
    if (proceso->instrucciones != NULL) {
        
        // TODO: Asegurate de usar la función correcta si tus instrucciones son char* o structs
        list_destroy_and_destroy_elements(proceso->instrucciones, free);
    }

    // Liberamos el string del path
    if (proceso->path_instrucciones != NULL) {
        free(proceso->path_instrucciones);
    }

    // 5. Finalmente, liberamos la estructura principal
    free(proceso);

    log_info(logger, "Estructuras y memoria del proceso %d liberadas correctamente.", pid);
}

void liberar_segmentos_proceso(t_proceso_memoria* proceso) {
    if (proceso->contexto == NULL) {
        return;
    }

    if (proceso->contexto->tabla_segmentos != NULL) {
        int cant_segmentos = list_size(proceso->contexto->tabla_segmentos);

        if (proceso->suspendido) {
            for (int i = 0; i < cant_segmentos; i++) {
                t_segmento_suspendido* seg_susp = list_get(proceso->contexto->tabla_segmentos, i);
                liberar_bloques_swap_segmento(seg_susp);
            }

            list_destroy_and_destroy_elements(
                proceso->contexto->tabla_segmentos,
                destruir_segmento_suspendido);
        } else {
            for (int i = 0; i < cant_segmentos; i++) {
                t_segmento* seg = list_get(proceso->contexto->tabla_segmentos, i);
                liberar_segmento_fisico(seg);
            }

            list_destroy_and_destroy_elements(
                proceso->contexto->tabla_segmentos,
                free);
        }

        proceso->contexto->tabla_segmentos = NULL;
    }
    
    free(proceso->contexto);
    proceso->contexto = NULL; 
}


// Función auxiliar para ordenar la lista de huecos de menor a mayor base
bool _ordenar_huecos_por_base(void* a, void* b) {
    t_hueco* hueco1 = (t_hueco*) a;
    t_hueco* hueco2 = (t_hueco*) b;
    return hueco1->base < hueco2->base;
}

void consolidar_huecos_libres() {
    if (list_size(huecos_libres) <= 1) { // En caso de que solo haya huecos <= 1
        return; 
    }

    // A. Ordenamos todos los huecos por su dirección física (de izquierda a derecha en RAM)
    list_sort(huecos_libres, _ordenar_huecos_por_base);

    // B. Recorremos la lista buscando huecos pegados
    for (int i = 0; i < list_size(huecos_libres) - 1; i++) {
        t_hueco* hueco_actual = list_get(huecos_libres, i);
        t_hueco* hueco_siguiente = list_get(huecos_libres, i + 1);

        // ¿Dónde termina el hueco actual? base + tamaño
        uint32_t fin_hueco_actual = hueco_actual->base + hueco_actual->tamanio;

        // Si el hueco actual termina exactamente donde empieza el siguiente, los fusionamos
        if (fin_hueco_actual == hueco_siguiente->base) {
            
            // Sumamos el tamaño del hueco siguiente al hueco actual
            hueco_actual->tamanio += hueco_siguiente->tamanio;
            
            // Removemos el hueco siguiente de la lista (porque ya fue absorbido)
            list_remove(huecos_libres, i + 1);
            
            // Liberamos la memoria de la estructura t_hueco que ya no usamos
            free(hueco_siguiente);
            i--; 
        }
    }
}

void liberar_segmento_fisico(t_segmento* seg) {
    if (seg == NULL) {
        return;
    }

    t_hueco* nuevo_hueco = malloc(sizeof(t_hueco));

    if (nuevo_hueco == NULL) {
        log_error(logger, "No se pudo reservar el hueco del segmento liberado");
        return;
    }
    
    nuevo_hueco->base = seg->base;
    nuevo_hueco->tamanio = seg->tamanio;
    
    pthread_mutex_lock(&mutex_huecos);
    list_add(huecos_libres, nuevo_hueco);
    consolidar_huecos_libres();
    pthread_mutex_unlock(&mutex_huecos);
}

// ---- FIN DE FINALIZACION DE PROCESOS ----

void actualizar_espacio_hueco(t_hueco* hueco, uint32_t tamanio_ocupado) {
    
    // Verifico si el segmento ocupa la totalidad del hueco
    if (hueco->tamanio == tamanio_ocupado) { // Si se llena por completo

        // Lo sacamos de la lista global pasándole el puntero exacto.
        list_remove_element(huecos_libres, hueco);
        free(hueco);
        
    } else { // Actualizamos el espacio sobrante.

        // El hueco ahora arranca más adelante (desplazamos la base)
        hueco->base += tamanio_ocupado;
        
        // Reducimos el tamaño disponible del hueco
        hueco->tamanio -= tamanio_ocupado;
        
    }
}

// ==========================================
// OPERACIONES CPU
// ==========================================

bool atender_fetch_instruccion(int socket_cpu,const void* payload,uint32_t payload_size) {

    t_fetch_cpu solicitud;
    memcpy(&solicitud, payload, sizeof(solicitud));

    char* instruccion = NULL;

    pthread_mutex_lock(&mutex_procesos);

    t_proceso_memoria* proceso = buscar_proceso_por_pid((int) solicitud.pid);

    if (proceso != NULL &&
        proceso->instrucciones != NULL &&
        solicitud.program_counter < (uint32_t) list_size(proceso->instrucciones)) {
        instruccion = string_duplicate(
            list_get(proceso->instrucciones, (int) solicitud.program_counter)
        );
    }

    pthread_mutex_unlock(&mutex_procesos);

    if (instruccion == NULL) {
        log_error(logger,
            "No se encontró la instrucción del PID %u para PC %u",
            solicitud.pid,
            solicitud.program_counter);
        return false;
    }

    usleep(config_kernel_memory.instruction_delay * 1000);

    bool respuesta_enviada = enviar_mensaje(socket_cpu,OPCODE_INSTRUCTION_RSP,instruccion,(uint32_t) strlen(instruccion) + 1);

    log_info(logger,"## PID: %u - Obtener instrucción: %u - Instrucción: %s",
        solicitud.pid,
        solicitud.program_counter,
        instruccion
    );

    free(instruccion);
    return respuesta_enviada;
}

bool atender_solicitud_contexto(int socket_cpu,const void* payload,uint32_t payload_size) {

    uint32_t pid;
    t_registros registros;
    bool proceso_encontrado = false;

    memcpy(&pid, payload, sizeof(pid));

    pthread_mutex_lock(&mutex_procesos);

    t_proceso_memoria* proceso = buscar_proceso_por_pid((int) pid);

    if (proceso != NULL && proceso->contexto != NULL) {
        registros = proceso->contexto->registros;
        proceso_encontrado = true;
    }

    pthread_mutex_unlock(&mutex_procesos);

    if (!proceso_encontrado) {
        log_error(logger, "No se encontró el contexto del PID %u", pid);
        return false;
    }

    return enviar_mensaje(socket_cpu,OPCODE_CONTEXT_RSP,&registros,sizeof(registros));
}

bool atender_guardado_contexto(int socket_cpu,const void* payload,uint32_t payload_size) {

    uint32_t pid;
    t_registros registros;
    bool contexto_guardado = false;

    memcpy(&pid, payload, sizeof(pid));
    memcpy(&registros,(const char*) payload + sizeof(pid),sizeof(registros));

    pthread_mutex_lock(&mutex_procesos);

    t_proceso_memoria* proceso = buscar_proceso_por_pid((int) pid);

    if (proceso != NULL && proceso->contexto != NULL) {
        proceso->contexto->registros = registros;
        contexto_guardado = true;
    }

    pthread_mutex_unlock(&mutex_procesos);

    if (!contexto_guardado) {
        log_error(logger, "No se pudo guardar el contexto del PID %u", pid);
        return false;
    }

    log_info(logger, "## Contexto guardado para PID: %u", pid);
    return enviar_mensaje(socket_cpu, OPCODE_ACK, NULL, 0);
}

bool atender_solicitud_tabla_segmentos(int socket_cpu,const void* payload,uint32_t payload_size) {
    if (socket_cpu < 0 || payload == NULL || payload_size != sizeof(uint32_t)) {
        log_error(logger, "Solicitud de tabla de segmentos invalida");
        return false;
    }

    uint32_t pid;
    memcpy(&pid, payload, sizeof(pid));

    if (pid > INT_MAX) {
        log_error(logger, "PID invalido para solicitar tabla de segmentos: %u", pid);
        return false;
    }

    const uint32_t tamanio_cabecera = sizeof(uint32_t) * 2;
    const uint32_t tamanio_segmento = sizeof(uint32_t) * 3;
    uint32_t cantidad = 0;
    uint32_t tamanio_respuesta;
    void* respuesta = NULL;

    pthread_mutex_lock(&mutex_procesos);

    t_proceso_memoria* proceso = buscar_proceso_por_pid((int) pid);

    if (proceso != NULL &&
        !proceso->suspendido &&
        proceso->contexto != NULL &&
        proceso->contexto->tabla_segmentos != NULL) {

        cantidad = (uint32_t) list_size(proceso->contexto->tabla_segmentos);
    }

    if (cantidad > (UINT32_MAX - tamanio_cabecera) / tamanio_segmento) {
        log_error(logger, "La tabla de segmentos del PID %u es demasiado grande", pid);
        pthread_mutex_unlock(&mutex_procesos);
        return false;
    }

    tamanio_respuesta = tamanio_cabecera + cantidad * tamanio_segmento;
    respuesta = malloc(tamanio_respuesta);

    if (respuesta == NULL) {
        log_error(logger, "No se pudo reservar la respuesta de tabla de segmentos del PID %u", pid);
        pthread_mutex_unlock(&mutex_procesos);
        return false;
    }

    uint32_t offset = 0;
    memcpy((uint8_t*) respuesta + offset, &pid, sizeof(pid));
    offset += sizeof(pid);
    memcpy((uint8_t*) respuesta + offset, &cantidad, sizeof(cantidad));
    offset += sizeof(cantidad);

    for (uint32_t i = 0; i < cantidad; i++) {
        t_segmento* segmento = list_get(proceso->contexto->tabla_segmentos, (int) i);

        if (segmento == NULL || segmento->id_segmento < 0) {
            log_error(logger, "Segmento invalido en la tabla del PID %u", pid);
            free(respuesta);
            pthread_mutex_unlock(&mutex_procesos);
            return false;
        }

        uint32_t segment_id = (uint32_t) segmento->id_segmento;
        memcpy((uint8_t*) respuesta + offset, &segment_id, sizeof(segment_id));
        offset += sizeof(segment_id);
        memcpy((uint8_t*) respuesta + offset, &segmento->base, sizeof(segmento->base));
        offset += sizeof(segmento->base);
        memcpy((uint8_t*) respuesta + offset, &segmento->tamanio, sizeof(segmento->tamanio));
        offset += sizeof(segmento->tamanio);
    }

    pthread_mutex_unlock(&mutex_procesos);

    bool enviado = enviar_mensaje(
        socket_cpu,
        OPCODE_SEGMENT_TABLE,
        respuesta,
        tamanio_respuesta
    );

    free(respuesta);
    return enviado;
}
