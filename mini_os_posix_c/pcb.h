#ifndef PCB_H
#define PCB_H

#define MAX_PROCESSES 100
#define NUM_RESOURCES 3

typedef enum {
    STATE_NEW,
    STATE_READY,
    STATE_RUNNING,
    STATE_WAITING,
    STATE_TERMINATED
} ProcessState;

typedef struct {
    int pid;
    char name[32];
    ProcessState state;
    int priority;          // Emergency Level (1: Highest, 5: Lowest)
    int burst_time;        // Total CPU burst required (in seconds or ticks)
    int remaining_time;    // Remaining execution time
    int memory_size;       // Memory size required in KB
    int memory_address;    // Allocated physical memory address (-1 if not allocated)
    
    // Resource arrays: 0=Ambulances, 1=Fire Trucks, 2=Police Cars
    int resources_allocated[NUM_RESOURCES];
    int resources_requested[NUM_RESOURCES];
    
    // Timing metrics
    int arrival_time;      // Tick index when process arrived
    int start_time;        // Tick index when process first started running
    int finish_time;       // Tick index when process completed
    int waiting_time;      // Total time spent in READY state
    int turnaround_time;  // Finish time - Arrival time
} PCB;

// Functions to manage process list
void pcb_init(void);
PCB* pcb_create(const char* name, int priority, int burst_time, int memory_size);
PCB* pcb_get_by_pid(int pid);
void pcb_terminate(int pid);
void pcb_change_state(int pid, ProcessState new_state);
int pcb_get_all(PCB** out_array);

#endif // PCB_H
