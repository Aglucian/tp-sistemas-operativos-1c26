#include "operaciones.h"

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