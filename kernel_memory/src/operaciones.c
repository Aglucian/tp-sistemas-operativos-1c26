#include "operaciones.h"
#include "utils.h"

// ==========================================
// OPERACIONES DE INSTRUCCIONES
// ==========================================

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

    proceso->path_instrucciones = string_from_format("%s/%s", config_kernel_memory.scripts_basepath,path_relativo);

    proceso->contexto->pid = pid;
    proceso->contexto->tabla_segmentos = list_create();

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
    
    if (existe_proceso(pid)) {
        log_warning(logger,  "Ya existe un proceso con PID %d",pid);
        return false;
    }

    t_proceso_memoria* proceso = crear_proceso_memoria(pid, path_relativo);

    if (proceso == NULL) {
        log_error(logger, "No se pudo crear el proceso PID %d",pid);
        return false;
    }

    pthread_mutex_lock(&mutex_procesos);
    list_add(procesos, proceso);
    pthread_mutex_unlock(&mutex_procesos);

    log_info(logger,"## PID: %d - Proceso Creado",pid);

    return true;
}

bool existe_proceso(int pid) {
    bool coincide_pid(void* elemento) {
        t_proceso_memoria* proceso =
            (t_proceso_memoria*) elemento;

        return proceso->pid == pid;
    }

    pthread_mutex_lock(&mutex_procesos);

    bool existe =  list_any_satisfy(procesos, coincide_pid);

    pthread_mutex_unlock(&mutex_procesos);

    return existe;
}

void atender_creacion_proceso(int socket) {
    int32_t pid;
    int32_t longitud_path;

    if (recv(socket, &pid, sizeof(int32_t), MSG_WAITALL) <= 0 ||
        recv(socket, &longitud_path, sizeof(int32_t), MSG_WAITALL) <= 0 ||
        longitud_path <= 0) {

        log_error(logger, "Error al recibir los datos para crear el proceso");
        return;
    }

    char* path_relativo = malloc(longitud_path);

    if (path_relativo == NULL ||
        recv(socket, path_relativo, longitud_path, MSG_WAITALL) <= 0) {

        log_error(logger, "Error al recibir el path del proceso PID %d", pid);
        free(path_relativo);
        return;
    }

    int32_t respuesta = registrar_proceso(pid, path_relativo) ? 0 : -1;

    send(socket, &respuesta, sizeof(int32_t), 0);

    free(path_relativo);
}

//CREAR SEGMENTO

t_resultado_segmento crear_segmento(int pid,int id_segmento,uint32_t tamanio) {
    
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
        asignar_segmento(proceso, id_segmento, tamanio, hueco);

        pthread_mutex_unlock(&mutex_huecos);
        pthread_mutex_unlock(&mutex_procesos);

        return SEGMENTO_CREADO;
    }

    uint32_t espacio_total = obtener_espacio_libre_total();

    pthread_mutex_unlock(&mutex_huecos);
    pthread_mutex_unlock(&mutex_procesos);

    if (espacio_total >= tamanio) {
        return NECESITA_COMPACTACION;
    }

    return SIN_MEMORIA;
}

void atender_creacion_segmento(int socket) {
    int32_t pid;
    int32_t id_segmento;
    uint32_t tamanio;

    recv(socket, &pid, sizeof(int32_t), MSG_WAITALL);
    recv(socket, &id_segmento, sizeof(int32_t), MSG_WAITALL);
    recv(socket, &tamanio, sizeof(uint32_t), MSG_WAITALL);

    t_resultado_segmento resultado = crear_segmento(pid, id_segmento, tamanio);

    send(socket, &resultado, sizeof(t_resultado_segmento), 0);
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

void atender_eliminacion_segmento(int socket) {
    int32_t pid;
    int32_t id_segmento;

    recv(socket, &pid, sizeof(int32_t), MSG_WAITALL);
    recv(socket, &id_segmento, sizeof(int32_t), MSG_WAITALL);

    t_resultado_segmento resultado = eliminar_segmento(pid, id_segmento);

    send(socket,&resultado,sizeof(t_resultado_segmento),0);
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

bool enviar_todo(int socket, const void* datos, size_t tamanio) {
    size_t bytes_enviados = 0;

    while (bytes_enviados < tamanio) {
        ssize_t resultado = send(socket,(const char*) datos + bytes_enviados,tamanio - bytes_enviados,0);

        if (resultado <= 0) {
            return false;
        }
        bytes_enviados += (size_t) resultado;
    }

    return true;
}

bool recibir_todo(int socket, void* destino, size_t tamanio) {
    size_t bytes_recibidos = 0;

    while (bytes_recibidos < tamanio) {
        ssize_t resultado = recv(socket,(char*) destino + bytes_recibidos,tamanio - bytes_recibidos,0);

        if (resultado <= 0) {
            return false;
        }
        bytes_recibidos += (size_t) resultado;
    }

    return true;
}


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

        if (direccion_global >= inicio && direccion_global < fin) {
            encontrado = stick;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_memory_sticks);

    return encontrado;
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
    uint32_t codigo = OPCODE_KM_MS_READ;
    uint32_t payload_size = sizeof(uint32_t) * 2;

    uint32_t codigo_respuesta;
    uint32_t payload_respuesta;
    uint32_t tamanio_respuesta;

    pthread_mutex_lock(&stick->mutex_socket);

    bool envio_exitoso = enviar_todo(stick->socket,&codigo,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,&payload_size,sizeof(uint32_t)) && 
        enviar_todo(stick->socket,&direccion_local,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,&tamanio,sizeof(uint32_t));

    if (!envio_exitoso) {
        pthread_mutex_unlock(&stick->mutex_socket);

        log_error(logger,"No se pudo enviar la lectura al Memory Stick");

        return false;
    }

    bool encabezado_recibido =  recibir_todo(stick->socket,&codigo_respuesta,sizeof(uint32_t)) &&
        recibir_todo(stick->socket,&payload_respuesta,sizeof(uint32_t)) &&
        recibir_todo(stick->socket,&tamanio_respuesta,sizeof(uint32_t));

    if (!encabezado_recibido ||
        codigo_respuesta != OPCODE_KM_MS_READ_RSP ||
        tamanio_respuesta != tamanio ||
        payload_respuesta != sizeof(uint32_t) + tamanio) {

        pthread_mutex_unlock(&stick->mutex_socket);

        log_error(logger,"Respuesta de lectura inválida del Memory Stick");

        return false;
    }

    bool lectura_exitosa = recibir_todo(stick->socket,destino,tamanio);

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
    uint32_t codigo = OPCODE_KM_MS_WRITE;
    uint32_t payload_size =
        sizeof(uint32_t) * 2 + tamanio;

    uint32_t codigo_respuesta;
    uint32_t payload_respuesta;

    pthread_mutex_lock(&stick->mutex_socket);

    bool envio_exitoso = enviar_todo(stick->socket,&codigo,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,&payload_size,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,&direccion_local,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,&tamanio,sizeof(uint32_t)) &&
        enviar_todo(stick->socket,datos,tamanio);

    if (!envio_exitoso) {
        pthread_mutex_unlock(&stick->mutex_socket);

        log_error(logger,"No se pudo enviar la escritura al Memory Stick");

        return false;
    }

    bool respuesta_recibida = recibir_todo(stick->socket,&codigo_respuesta,sizeof(uint32_t)) &&
        recibir_todo(stick->socket,&payload_respuesta,sizeof(uint32_t));

    pthread_mutex_unlock(&stick->mutex_socket);

    if (!respuesta_recibida ||
        codigo_respuesta != OPCODE_ACK ||
        payload_respuesta != 0) {

        log_error(logger,"Respuesta de escritura inválida del Memory Stick");

        return false;
    }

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

void atender_lectura_datos(int socket) {
    int32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;

    if (recv(socket,&pid,sizeof(int32_t),MSG_WAITALL) <= 0 ||
        recv(socket,&direccion_logica,sizeof(uint32_t),MSG_WAITALL) <= 0 ||
        recv(socket,&tamanio,sizeof(uint32_t),MSG_WAITALL) <= 0) {

        log_error(logger,"No se pudieron recibir los datos de lectura");

        return;
    }

    pthread_mutex_lock(&mutex_operaciones_memoria);

    uint32_t direccion_fisica;

    bool traduccion_exitosa = traducir_direccion_logica(pid,direccion_logica,tamanio,&direccion_fisica);

    if (!traduccion_exitosa) {
        pthread_mutex_unlock(&mutex_operaciones_memoria);

        t_resultado_memoria resultado = ERROR_MEMORIA;

        send(socket,&resultado,sizeof(t_resultado_memoria),0);

        return;
    }

    void* datos = leer_memoria_global(direccion_fisica,tamanio);

    pthread_mutex_unlock(&mutex_operaciones_memoria);

    if (datos == NULL) {
        t_resultado_memoria resultado = ERROR_MEMORIA;

        send(socket,&resultado,sizeof(t_resultado_memoria),0);

        return;
    }

    t_resultado_memoria resultado = MEMORIA_LEIDA;

    send(socket,&resultado,sizeof(t_resultado_memoria),0);

    send(socket,&tamanio,sizeof(uint32_t),0);

    enviar_todo(socket,datos,tamanio);

    log_info(logger,"## PID: %d - Lectura - Dir. Física: %u - Tamaño: %u",
        pid,
        direccion_fisica,
        tamanio
    );

    free(datos);
}

void atender_escritura_datos(int socket) {
    int32_t pid;
    uint32_t direccion_logica;
    uint32_t tamanio;

    if (recv(socket,&pid,sizeof(int32_t),MSG_WAITALL) <= 0 ||
        recv(socket,&direccion_logica,sizeof(uint32_t),MSG_WAITALL) <= 0 ||
        recv(socket,&tamanio,sizeof(uint32_t),MSG_WAITALL) <= 0 ||
        tamanio == 0) {

        log_error(logger,"No se pudieron recibir los datos de escritura");

        return;
    }

    void* datos = malloc(tamanio);

    if (datos == NULL) {
        t_resultado_memoria resultado = ERROR_MEMORIA;

        send(socket,&resultado,sizeof(t_resultado_memoria),0);

        return;
    }

    if (!recibir_todo(socket,datos,tamanio)) {

        log_error(logger,"No se pudieron recibir los bytes a escribir");

        free(datos);
        return;
    }

    pthread_mutex_lock(&mutex_operaciones_memoria);

    uint32_t direccion_fisica;

    bool traduccion_exitosa = traducir_direccion_logica(pid,direccion_logica,tamanio,&direccion_fisica);

    bool escritura_exitosa = false;

    if (traduccion_exitosa) {
        escritura_exitosa = escribir_memoria_global(direccion_fisica,datos,tamanio);
    }

    pthread_mutex_unlock(&mutex_operaciones_memoria);

    free(datos);

    t_resultado_memoria resultado = escritura_exitosa ? MEMORIA_ESCRITA : ERROR_MEMORIA;

    send(socket,&resultado,sizeof(t_resultado_memoria),0);

    if (escritura_exitosa) {
        log_info(logger,"## PID: %d - Escritura - Dir. Física: %u - Tamaño: %u",
            pid,
            direccion_fisica,
            tamanio
        );
    }
}

//////////////////////////////////////////////////////////////////////////////////////
char* obtener_instruccion_por_pc(int32_t pid, int32_t pc) {
    log_info(logger, "## PID: %d - Obtener instrucción - PC: %d", pid, pc);

    // MOCK: En el TP real vas a tener que buscar el Path del archivo asociado a este PID.
    // Por ahora, vamos a simular que lo abrimos. 
    // Acá iría: FILE* archivo = fopen(path_del_pid, "r");
    
    char instruccion_leida[64] = "EXIT"; // Valor por defecto si el PC se pasa de largo
    
    // Simulación de lectura lógica según tu código anterior:
    if (pc == 0) strcpy(instruccion_leida, "SET AX 10");
    else if (pc == 1) strcpy(instruccion_leida, "SUM AX BX");

    // Log obligatorio
    log_info(logger, "## PID: %d - Obtener instrucción: %d - Instrucción: %s", pid, pc, instruccion_leida);

    // Retornamos un duplicado en memoria dinámica para que comunicacion.c pueda enviarlo y luego hacerle free()
    return string_duplicate(instruccion_leida);
}

// ==========================================
// OPERACIONES DE MEMORIA (MOCK)
// ==========================================
int32_t mock_leer_memoria(int32_t pid, int32_t direccion_logica, int32_t tamanio, char** datos_salida) {
    // Por ahora direccion fisica es un mock (podría ser igual a la lógica para probar)
    int32_t dir_fisica_mock = direccion_logica; 

    // Log obligatorio
    log_info(logger, "## PID: %d - LEER - Dir. Física: %d - Tamaño: %d", pid, dir_fisica_mock, tamanio);
    
    // Generamos los datos mockeados ('A') y se los pasamos al puntero doble
    *datos_salida = malloc(tamanio);
    memset(*datos_salida, 'A', tamanio);
    
    return 0; // Código OK
}

int32_t mock_escribir_memoria(int32_t pid, int32_t direccion_logica, int32_t tamanio) {
    int32_t dir_fisica_mock = direccion_logica; 

    // Log obligatorio
    log_info(logger, "## PID: %d - ESCRIBIR - Dir. Física: %d - Tamaño: %d", pid, dir_fisica_mock, tamanio);

    return 0;
}

int32_t mock_guardar_contexto(int32_t pid, int32_t registros[4]) {
    // Acá en el futuro actualizarías la estructura administrativa del PID
    log_info(logger, "## Contexto Guardado para PID: %d (Mock)", pid);
    return 0; 
}

void mock_obtener_contexto(int32_t pid, int32_t registros_salida[4]) {
    log_info(logger, "## Contexto Solicitado para PID: %d (Mock)", pid);
    
    // Cargamos los registros con valores dummy
    registros_salida[0] = 1;
    registros_salida[1] = 2;
    registros_salida[2] = 3;
    registros_salida[3] = 4;
}