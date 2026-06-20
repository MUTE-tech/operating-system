#include "scheduler.h"
#include <stdio.h>
#include <pthread.h>
#include <string.h>

static SchedulerAlgorithm active_algorithm = ALGO_FCFS;
static int time_quantum = 2;
static int rr_quantum_counter = 0;
static int current_running_pid = -1;

static int total_ticks_elapsed = 0;
static int busy_ticks_count = 0;
static pthread_mutex_t sched_mutex = PTHREAD_MUTEX_INITIALIZER;

void scheduler_init(void) {
    pthread_mutex_lock(&sched_mutex);
    active_algorithm = ALGO_FCFS;
    time_quantum = 2;
    rr_quantum_counter = 0;
    current_running_pid = -1;
    total_ticks_elapsed = 0;
    busy_ticks_count = 0;
    pthread_mutex_unlock(&sched_mutex);
}

void scheduler_set_algorithm(SchedulerAlgorithm algo) {
    pthread_mutex_lock(&sched_mutex);
    active_algorithm = algo;
    rr_quantum_counter = 0;
    // If preemptive, we might switch processes, so we'll evaluate on next tick
    pthread_mutex_unlock(&sched_mutex);
}

SchedulerAlgorithm scheduler_get_algorithm(void) {
    SchedulerAlgorithm result;
    pthread_mutex_lock(&sched_mutex);
    result = active_algorithm;
    pthread_mutex_unlock(&sched_mutex);
    return result;
}

const char* scheduler_get_algo_name(void) {
    switch (scheduler_get_algorithm()) {
        case ALGO_FCFS: return "First Come First Serve (FCFS)";
        case ALGO_SJF: return "Shortest Remaining Time First (SJF Preemptive)";
        case ALGO_PRIORITY: return "Priority Scheduling (Preemptive)";
        case ALGO_RR: return "Round Robin (RR)";
        default: return "Unknown";
    }
}

void scheduler_set_quantum(int quantum) {
    pthread_mutex_lock(&sched_mutex);
    time_quantum = quantum;
    pthread_mutex_unlock(&sched_mutex);
}

int scheduler_get_quantum(void) {
    int result;
    pthread_mutex_lock(&sched_mutex);
    result = time_quantum;
    pthread_mutex_unlock(&sched_mutex);
    return result;
}

void scheduler_reset_metrics(void) {
    pthread_mutex_lock(&sched_mutex);
    total_ticks_elapsed = 0;
    busy_ticks_count = 0;
    pthread_mutex_unlock(&sched_mutex);
}

int scheduler_tick(int current_tick) {
    pthread_mutex_lock(&sched_mutex);
    total_ticks_elapsed++;
    
    PCB* processes[MAX_PROCESSES];
    int count = pcb_get_all(processes);
    
    // 1. Update waiting time for all READY processes
    for (int i = 0; i < count; i++) {
        if (processes[i]->state == STATE_READY) {
            processes[i]->waiting_time++;
        }
    }
    
    PCB* current = NULL;
    if (current_running_pid != -1) {
        current = pcb_get_by_pid(current_running_pid);
        // If the process was terminated externally or is done, reset
        if (!current || current->state != STATE_RUNNING) {
            current_running_pid = -1;
            current = NULL;
            rr_quantum_counter = 0;
        }
    }
    
    PCB* selected = NULL;
    
    // 2. Select next process based on algorithm
    if (active_algorithm == ALGO_FCFS) {
        // FCFS: Non-preemptive. If something is running, keep running it.
        if (current) {
            selected = current;
        } else {
            // Find READY process with earliest arrival time (or lowest PID)
            int best_arrival = 999999;
            for (int i = 0; i < count; i++) {
                if (processes[i]->state == STATE_READY) {
                    if (processes[i]->arrival_time < best_arrival) {
                        best_arrival = processes[i]->arrival_time;
                        selected = processes[i];
                    }
                }
            }
        }
    } 
    else if (active_algorithm == ALGO_SJF) {
        // SJF Preemptive (Shortest Remaining Time First)
        int min_remaining = 999999;
        
        // Include currently running process in the pool
        if (current) {
            min_remaining = current->remaining_time;
            selected = current;
        }
        
        for (int i = 0; i < count; i++) {
            if (processes[i]->state == STATE_READY) {
                if (processes[i]->remaining_time < min_remaining) {
                    min_remaining = processes[i]->remaining_time;
                    selected = processes[i];
                }
            }
        }
    } 
    else if (active_algorithm == ALGO_PRIORITY) {
        // Priority Preemptive (Lower number = higher priority)
        int highest_priority = 999;
        
        if (current) {
            highest_priority = current->priority;
            selected = current;
        }
        
        for (int i = 0; i < count; i++) {
            if (processes[i]->state == STATE_READY) {
                // If priority is higher, or same priority but earlier arrival
                if (processes[i]->priority < highest_priority) {
                    highest_priority = processes[i]->priority;
                    selected = processes[i];
                }
            }
        }
    } 
    else if (active_algorithm == ALGO_RR) {
        // Round Robin: Preemptive by time quantum
        if (current) {
            rr_quantum_counter++;
            if (rr_quantum_counter < time_quantum) {
                selected = current;
            } else {
                // Time quantum expired! Yield.
                // Find next ready process starting from current's index + 1
                int current_idx = -1;
                for (int i = 0; i < count; i++) {
                    if (processes[i]->pid == current_running_pid) {
                        current_idx = i;
                        break;
                    }
                }
                
                // Search cyclically for a ready process
                for (int offset = 1; offset <= count; offset++) {
                    int check_idx = (current_idx + offset) % count;
                    if (processes[check_idx]->state == STATE_READY) {
                        selected = processes[check_idx];
                        break;
                    }
                }
                
                // If we found a different process, yield current
                if (selected && selected->pid != current->pid) {
                    current->state = STATE_READY;
                    rr_quantum_counter = 0;
                } else {
                    // No other ready process, keep running current
                    selected = current;
                    rr_quantum_counter = 0; // Reset quantum count for extension
                }
            }
        } else {
            // Nothing is running, pick the first ready process
            for (int i = 0; i < count; i++) {
                if (processes[i]->state == STATE_READY) {
                    selected = processes[i];
                    rr_quantum_counter = 0;
                    break;
                }
            }
        }
    }
    
    // 3. Execute the selected process
    if (selected) {
        // If a new process is context-switched in
        if (current && current->pid != selected->pid) {
            current->state = STATE_READY;
            rr_quantum_counter = 0;
        }
        
        if (selected->state == STATE_READY) {
            selected->state = STATE_RUNNING;
            if (selected->start_time == -1) {
                selected->start_time = current_tick;
            }
        }
        
        current_running_pid = selected->pid;
        selected->remaining_time--;
        busy_ticks_count++;
        
        int pid_val = selected->pid;
        
        // Terminate if finished
        if (selected->remaining_time <= 0) {
            selected->state = STATE_TERMINATED;
            selected->finish_time = current_tick + 1;
            selected->turnaround_time = selected->finish_time - selected->arrival_time;
            // Waiting time = Turnaround time - Burst time
            // (Note: wait time is also dynamically updated tick-by-tick, but this sets final metrics)
            selected->waiting_time = selected->turnaround_time - selected->burst_time;
            current_running_pid = -1;
            rr_quantum_counter = 0;
        }
        
        pthread_mutex_unlock(&sched_mutex);
        return pid_val;
    } else {
        current_running_pid = -1;
        rr_quantum_counter = 0;
        pthread_mutex_unlock(&sched_mutex);
        return -1; // Idle
    }
}

double scheduler_get_cpu_utilization(void) {
    double util = 0.0;
    pthread_mutex_lock(&sched_mutex);
    if (total_ticks_elapsed > 0) {
        util = ((double)busy_ticks_count / total_ticks_elapsed) * 100.0;
    }
    pthread_mutex_unlock(&sched_mutex);
    return util;
}

double scheduler_get_avg_waiting_time(void) {
    PCB* processes[MAX_PROCESSES];
    int count = pcb_get_all(processes);
    
    int sum = 0;
    int count_terminated_or_running = 0;
    
    for (int i = 0; i < count; i++) {
        if (processes[i]->state != STATE_NEW) {
            sum += processes[i]->waiting_time;
            count_terminated_or_running++;
        }
    }
    
    return count_terminated_or_running > 0 ? (double)sum / count_terminated_or_running : 0.0;
}

double scheduler_get_avg_turnaround_time(void) {
    PCB* processes[MAX_PROCESSES];
    int count = pcb_get_all(processes);
    
    int sum = 0;
    int count_terminated = 0;
    
    for (int i = 0; i < count; i++) {
        if (processes[i]->state == STATE_TERMINATED) {
            sum += processes[i]->turnaround_time;
            count_terminated++;
        }
    }
    
    return count_terminated > 0 ? (double)sum / count_terminated : 0.0;
}
