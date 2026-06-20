#include "deadlock.h"
#include <stdio.h>
#include <string.h>
#include <pthread.h>

static int available[NUM_RESOURCES] = {10, 5, 8}; // Total system resources: 10 Ambulances, 5 Fire Trucks, 8 Police Cars
static int max_claims[MAX_PROCESSES][NUM_RESOURCES];
static pthread_mutex_t deadlock_mutex = PTHREAD_MUTEX_INITIALIZER;

void deadlock_init(void) {
    pthread_mutex_lock(&deadlock_mutex);
    // Reset available resources
    available[RES_AMBULANCES] = 10;
    available[RES_FIRE_TRUCKS] = 5;
    available[RES_POLICE_CARS] = 8;
    memset(max_claims, 0, sizeof(max_claims));
    pthread_mutex_unlock(&deadlock_mutex);
}

void deadlock_set_max_claim(int pid, int r0, int r1, int r2) {
    pthread_mutex_lock(&deadlock_mutex);
    if (pid >= 0 && pid < MAX_PROCESSES) {
        max_claims[pid][0] = r0;
        max_claims[pid][1] = r1;
        max_claims[pid][2] = r2;
    }
    pthread_mutex_unlock(&deadlock_mutex);
}

void deadlock_get_available(int* out_resources) {
    pthread_mutex_lock(&deadlock_mutex);
    out_resources[0] = available[0];
    out_resources[1] = available[1];
    out_resources[2] = available[2];
    pthread_mutex_unlock(&deadlock_mutex);
}

void deadlock_get_process_resources(int pid, int* out_alloc, int* out_max, int* out_need) {
    pthread_mutex_lock(&deadlock_mutex);
    PCB* p = pcb_get_by_pid(pid);
    if (p) {
        for (int r = 0; r < NUM_RESOURCES; r++) {
            out_alloc[r] = p->resources_allocated[r];
            out_max[r] = (pid < MAX_PROCESSES) ? max_claims[pid][r] : 0;
            out_need[r] = out_max[r] - out_alloc[r];
            if (out_need[r] < 0) out_need[r] = 0;
        }
    } else {
        memset(out_alloc, 0, NUM_RESOURCES * sizeof(int));
        memset(out_max, 0, NUM_RESOURCES * sizeof(int));
        memset(out_need, 0, NUM_RESOURCES * sizeof(int));
    }
    pthread_mutex_unlock(&deadlock_mutex);
}

bool deadlock_check_safety(int* out_sequence, int* out_seq_len) {
    PCB* processes[MAX_PROCESSES];
    int count = pcb_get_all(processes);
    
    // Collect active processes
    int active_pids[MAX_PROCESSES];
    int allocation[MAX_PROCESSES][NUM_RESOURCES];
    int need[MAX_PROCESSES][NUM_RESOURCES];
    int active_count = 0;
    
    for (int i = 0; i < count; i++) {
        PCB* p = processes[i];
        if (p->state != STATE_TERMINATED) {
            active_pids[active_count] = p->pid;
            for (int r = 0; r < NUM_RESOURCES; r++) {
                allocation[active_count][r] = p->resources_allocated[r];
                int max_val = (p->pid < MAX_PROCESSES) ? max_claims[p->pid][r] : 0;
                int need_val = max_val - p->resources_allocated[r];
                need[active_count][r] = (need_val < 0) ? 0 : need_val;
            }
            active_count++;
        }
    }
    
    int work[NUM_RESOURCES];
    work[0] = available[0];
    work[1] = available[1];
    work[2] = available[2];
    
    bool finish[MAX_PROCESSES];
    memset(finish, 0, sizeof(finish));
    
    int seq_count = 0;
    bool found_process = true;
    
    while (found_process) {
        found_process = false;
        for (int i = 0; i < active_count; i++) {
            if (!finish[i]) {
                bool can_allocate = true;
                for (int r = 0; r < NUM_RESOURCES; r++) {
                    if (need[i][r] > work[r]) {
                        can_allocate = false;
                        break;
                    }
                }
                
                if (can_allocate) {
                    for (int r = 0; r < NUM_RESOURCES; r++) {
                        work[r] += allocation[i][r];
                    }
                    finish[i] = true;
                    if (out_sequence) {
                        out_sequence[seq_count] = active_pids[i];
                    }
                    seq_count++;
                    found_process = true;
                    break;
                }
            }
        }
    }
    
    if (out_seq_len) {
        *out_seq_len = seq_count;
    }
    
    // If all processes finished, then it is safe
    for (int i = 0; i < active_count; i++) {
        if (!finish[i]) {
            return false; // Unsafe state
        }
    }
    
    return true; // Safe state
}

bool deadlock_request_resources(int pid, int r0, int r1, int r2) {
    pthread_mutex_lock(&deadlock_mutex);
    PCB* p = pcb_get_by_pid(pid);
    if (!p || p->state == STATE_TERMINATED) {
        pthread_mutex_unlock(&deadlock_mutex);
        return false;
    }
    
    int request[NUM_RESOURCES] = {r0, r1, r2};
    int max_val[NUM_RESOURCES];
    for (int r = 0; r < NUM_RESOURCES; r++) {
        max_val[r] = (pid < MAX_PROCESSES) ? max_claims[pid][r] : 0;
        int need = max_val[r] - p->resources_allocated[r];
        if (request[r] > need) {
            // Error: Request exceeds max claim
            pthread_mutex_unlock(&deadlock_mutex);
            return false;
        }
    }
    
    // Check if resources are available
    for (int r = 0; r < NUM_RESOURCES; r++) {
        if (request[r] > available[r]) {
            // Insufficient resources - process must wait
            p->state = STATE_WAITING;
            p->resources_requested[0] = r0;
            p->resources_requested[1] = r1;
            p->resources_requested[2] = r2;
            pthread_mutex_unlock(&deadlock_mutex);
            return false;
        }
    }
    
    // Try temporary allocation
    for (int r = 0; r < NUM_RESOURCES; r++) {
        available[r] -= request[r];
        p->resources_allocated[r] += request[r];
    }
    
    // Check safety
    bool is_safe = deadlock_check_safety(NULL, NULL);
    
    if (is_safe) {
        // Safe: commit allocation
        p->resources_requested[0] = 0;
        p->resources_requested[1] = 0;
        p->resources_requested[2] = 0;
        
        // If it was waiting for resources and now got them, put back to READY
        if (p->state == STATE_WAITING) {
            p->state = STATE_READY;
        }
        pthread_mutex_unlock(&deadlock_mutex);
        return true;
    } else {
        // Unsafe: rollback allocation, process must wait
        for (int r = 0; r < NUM_RESOURCES; r++) {
            available[r] += request[r];
            p->resources_allocated[r] -= request[r];
        }
        p->state = STATE_WAITING;
        p->resources_requested[0] = r0;
        p->resources_requested[1] = r1;
        p->resources_requested[2] = r2;
        pthread_mutex_unlock(&deadlock_mutex);
        return false;
    }
}

void deadlock_force_allocate(int pid, int r0, int r1, int r2) {
    pthread_mutex_lock(&deadlock_mutex);
    PCB* p = pcb_get_by_pid(pid);
    if (p && p->state != STATE_TERMINATED) {
        int request[NUM_RESOURCES] = {r0, r1, r2};
        for (int r = 0; r < NUM_RESOURCES; r++) {
            // Allocate even if available becomes negative
            available[r] -= request[r];
            p->resources_allocated[r] += request[r];
        }
        p->resources_requested[0] = 0;
        p->resources_requested[1] = 0;
        p->resources_requested[2] = 0;
        if (p->state == STATE_WAITING) {
            p->state = STATE_READY;
        }
    }
    pthread_mutex_unlock(&deadlock_mutex);
}

void deadlock_release_resources(int pid) {
    pthread_mutex_lock(&deadlock_mutex);
    PCB* p = pcb_get_by_pid(pid);
    if (p) {
        for (int r = 0; r < NUM_RESOURCES; r++) {
            available[r] += p->resources_allocated[r];
            p->resources_allocated[r] = 0;
            p->resources_requested[r] = 0;
        }
    }
    pthread_mutex_unlock(&deadlock_mutex);
}

int deadlock_detect(int* out_deadlocked_pids, int max_pids) {
    pthread_mutex_lock(&deadlock_mutex);
    PCB* processes[MAX_PROCESSES];
    int count = pcb_get_all(processes);
    
    // In Banker's safety, if safety check fails, the processes that cannot finish are deadlocked
    int active_pids[MAX_PROCESSES];
    int allocation[MAX_PROCESSES][NUM_RESOURCES];
    int request[MAX_PROCESSES][NUM_RESOURCES];
    int active_count = 0;
    
    for (int i = 0; i < count; i++) {
        PCB* p = processes[i];
        if (p->state != STATE_TERMINATED) {
            active_pids[active_count] = p->pid;
            for (int r = 0; r < NUM_RESOURCES; r++) {
                allocation[active_count][r] = p->resources_allocated[r];
                // A process is waiting for its requested resources, or needs its remaining resources
                if (p->state == STATE_WAITING) {
                    request[active_count][r] = p->resources_requested[r];
                } else {
                    int max_val = (p->pid < MAX_PROCESSES) ? max_claims[p->pid][r] : 0;
                    int need = max_val - p->resources_allocated[r];
                    request[active_count][r] = (need < 0) ? 0 : need;
                }
            }
            active_count++;
        }
    }
    
    int work[NUM_RESOURCES];
    work[0] = available[0];
    work[1] = available[1];
    work[2] = available[2];
    
    bool finish[MAX_PROCESSES];
    memset(finish, 0, sizeof(finish));
    
    // If a process has zero allocation, it can be considered finished for safety detection
    for (int i = 0; i < active_count; i++) {
        bool has_alloc = false;
        for (int r = 0; r < NUM_RESOURCES; r++) {
            if (allocation[i][r] > 0) {
                has_alloc = true;
                break;
            }
        }
        if (!has_alloc) {
            finish[i] = true;
        }
    }
    
    bool found = true;
    while (found) {
        found = false;
        for (int i = 0; i < active_count; i++) {
            if (!finish[i]) {
                bool can_finish = true;
                for (int r = 0; r < NUM_RESOURCES; r++) {
                    if (request[i][r] > work[r]) {
                        can_finish = false;
                        break;
                    }
                }
                
                if (can_finish) {
                    for (int r = 0; r < NUM_RESOURCES; r++) {
                        work[r] += allocation[i][r];
                    }
                    finish[i] = true;
                    found = true;
                    break;
                }
            }
        }
    }
    
    int deadlocked_count = 0;
    for (int i = 0; i < active_count; i++) {
        if (!finish[i]) {
            if (deadlocked_count < max_pids) {
                out_deadlocked_pids[deadlocked_count] = active_pids[i];
            }
            deadlocked_count++;
        }
    }
    
    pthread_mutex_unlock(&deadlock_mutex);
    return deadlocked_count;
}
