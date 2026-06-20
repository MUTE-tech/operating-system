#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "pcb.h"

typedef enum {
    ALGO_FCFS,
    ALGO_SJF,
    ALGO_PRIORITY,
    ALGO_RR
} SchedulerAlgorithm;

void scheduler_init(void);
void scheduler_set_algorithm(SchedulerAlgorithm algo);
SchedulerAlgorithm scheduler_get_algorithm(void);
const char* scheduler_get_algo_name(void);
void scheduler_set_quantum(int quantum);
int scheduler_get_quantum(void);

// Run one scheduler tick. Returns PID of running process, or -1 if idle.
int scheduler_tick(int current_tick);

// Reset metrics
void scheduler_reset_metrics(void);

// Get metrics
double scheduler_get_cpu_utilization(void);
double scheduler_get_avg_waiting_time(void);
double scheduler_get_avg_turnaround_time(void);

#endif // SCHEDULER_H
