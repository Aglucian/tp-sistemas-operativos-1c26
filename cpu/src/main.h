#ifndef CPU_H_
#define CPU_H_

//Utils de cpu
#include <utils.h>

//Librerias sistema
#include <pthread.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/syscall.h>    

// Estructura auxiliar para pasarle datos al hilo
typedef struct {
    t_config_cpu* config;
    t_log* logger;
} t_args_hilo;

// Estructura de configuracion de CPU
typedef struct 
{
    char* ip_kernel_memory;
    char* puerto_kernel_memory;
    char* puerto_fin_kernel_memory;
    char* ip_kernel_scheduler;
    char* puerto_kernel_scheduler;
    char* puerto_fin_kernel_scheduler;
    char* ip_memory_stick;
    char* puerto_memory_stick;
    char* puerto_fin_memory_stick;
    char* log_level;
}t_config_cpu;


t_config_cpu cargar_configuracion(t_config*);
int iniciar_conexion_multipuerto(char*ip,char*puerto,char*puerto_fin,t_log* logger);
void* conexion(char* ip, char* puerto, t_log* logger,char* modulo);

/*vvvv----------Rutinas de conexion-----------vvvv*/
void* rutina_kernel_memory(void* arg);
void* rutina_kernel_scheduler(void* arg);
void* rutina_memory_stick(void* arg);
/*^^^^^---------Rutinas de conexion----------^^^^^*/

#endif /* CPU_H_ */