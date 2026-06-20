#ifndef DEADLOCK_H
#define DEADLOCK_H

#include "pcb.h"
#include <stdbool.h>

#define RES_AMBULANCES 0
#define RES_FIRE_TRUCKS 1
#define RES_POLICE_CARS 2

void deadlock_init(void);

// Set max claim for a process
void deadlock_set_max_claim(int pid, int r0, int r1, int r2);

// Check if a resource request is safe. Returns true if safe and allocates, false if unsafe and denies.
bool deadlock_request_resources(int pid, int r0, int r1, int r2);

// Force allocate resources even if unsafe (to demonstrate deadlocks)
void deadlock_force_allocate(int pid, int r0, int r1, int r2);

// Release resources allocated to a process
void deadlock_release_resources(int pid);

// Get available resources
void deadlock_get_available(int* out_resources);

// Get allocation and max need for a specific process
void deadlock_get_process_resources(int pid, int* out_alloc, int* out_max, int* out_need);

// Run Banker's Safety algorithm. Returns true if safe, false if deadlock/unsafe. 
// If safe, optionally writes the safe sequence into out_sequence.
bool deadlock_check_safety(int* out_sequence, int* out_seq_len);

// Detect deadlock processes (processes that are waiting and cannot proceed)
int deadlock_detect(int* out_deadlocked_pids, int max_pids);

#endif // DEADLOCK_H
