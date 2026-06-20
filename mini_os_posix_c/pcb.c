#include "pcb.h"
#include <string.h>
#include <stdio.h>
#include <pthread.h>

static PCB process_table[MAX_PROCESSES];
static int process_count = 0;
static int next_pid = 1;
static pthread_mutex_t pcb_mutex = PTHREAD_MUTEX_INITIALIZER;

void pcb_init(void) {
    pthread_mutex_lock(&pcb_mutex);
    process_count = 0;
    next_pid = 1;
    memset(process_table, 0, sizeof(process_table));
    pthread_mutex_unlock(&pcb_mutex);
}

PCB* pcb_create(const char* name, int priority, int burst_time, int memory_size) {
    pthread_mutex_lock(&pcb_mutex);
    if (process_count >= MAX_PROCESSES) {
        pthread_mutex_unlock(&pcb_mutex);
        return NULL;
    }
    
    int index = process_count++;
    PCB* p = &process_table[index];
    
    p->pid = next_pid++;
    strncpy(p->name, name, sizeof(p->name) - 1);
    p->name[sizeof(p->name) - 1] = '\0';
    
    p->state = STATE_NEW;
    p->priority = priority;
    p->burst_time = burst_time;
    p->remaining_time = burst_time;
    p->memory_size = memory_size;
    p->memory_address = -1; // Not yet allocated
    
    memset(p->resources_allocated, 0, sizeof(p->resources_allocated));
    memset(p->resources_requested, 0, sizeof(p->resources_requested));
    
    p->arrival_time = -1;
    p->start_time = -1;
    p->finish_time = -1;
    p->waiting_time = 0;
    p->turnaround_time = 0;
    
    pthread_mutex_unlock(&pcb_mutex);
    return p;
}

PCB* pcb_get_by_pid(int pid) {
    PCB* result = NULL;
    pthread_mutex_lock(&pcb_mutex);
    for (int i = 0; i < process_count; i++) {
        if (process_table[i].pid == pid) {
            result = &process_table[i];
            break;
        }
    }
    pthread_mutex_unlock(&pcb_mutex);
    return result;
}

void pcb_terminate(int pid) {
    pthread_mutex_lock(&pcb_mutex);
    for (int i = 0; i < process_count; i++) {
        if (process_table[i].pid == pid) {
            process_table[i].state = STATE_TERMINATED;
            break;
        }
    }
    pthread_mutex_unlock(&pcb_mutex);
}

void pcb_change_state(int pid, ProcessState new_state) {
    pthread_mutex_lock(&pcb_mutex);
    for (int i = 0; i < process_count; i++) {
        if (process_table[i].pid == pid) {
            process_table[i].state = new_state;
            break;
        }
    }
    pthread_mutex_unlock(&pcb_mutex);
}

int pcb_get_all(PCB** out_array) {
    pthread_mutex_lock(&pcb_mutex);
    for (int i = 0; i < process_count; i++) {
        out_array[i] = &process_table[i];
    }
    int count = process_count;
    pthread_mutex_unlock(&pcb_mutex);
    return count;
}
