#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <pthread.h>
#include <string.h>
#include <signal.h>

#ifdef _WIN32
    #include <windows.h>
    #define sleep_ms(x) Sleep(x)
#else
    #include <unistd.h>
    #define sleep_ms(x) usleep((x) * 1000)
#endif

/* ---- graceful Ctrl+C shutdown ---- */
static volatile bool g_shutdown = false;
static void on_signal(int sig) { (void)sig; g_shutdown = true; }

#include "pcb.h"
#include "scheduler.h"
#include "memory.h"
#include "deadlock.h"
#include "ipc.h"
#include "fs.h"
#include "server.h"

// Global simulation control variables
int system_tick_index = 0;
bool simulation_running = false;
static pthread_t clock_thread;
static bool clock_running = false;
static pthread_mutex_t sim_mutex = PTHREAD_MUTEX_INITIALIZER;

// Flags to coordinate IPC demo messages once
static bool msg_sent_fire = false;
static bool msg_sent_police = false;

// Step the simulation by one CPU tick
void step_simulation(void) {
    pthread_mutex_lock(&sim_mutex);
    
    PCB* processes[MAX_PROCESSES];
    int count = pcb_get_all(processes);
    
    // 1. Process Memory Admission: Try to allocate memory for NEW processes
    for (int i = 0; i < count; i++) {
        PCB* p = processes[i];
        if (p->state == STATE_NEW) {
            int addr = memory_allocate(p->pid, p->memory_size);
            if (addr != -1) {
                p->memory_address = addr;
                p->state = STATE_READY;
                p->arrival_time = system_tick_index;
                fs_log_event("Memory Allocated: Process %d (%s) admitted at address %dKB (Size: %dKB)", 
                    p->pid, p->name, addr, p->memory_size);
            } else {
                fs_log_event("Memory Allocation Waiting: Process %d (%s) needs %dKB memory", 
                    p->pid, p->name, p->memory_size);
            }
        }
    }
    
    // 2. Run CPU scheduler for one tick
    int prev_running_pid = -1;
    for (int i = 0; i < count; i++) {
        if (processes[i]->state == STATE_RUNNING) {
            prev_running_pid = processes[i]->pid;
        }
    }
    
    int running_pid = scheduler_tick(system_tick_index);
    
    if (running_pid != -1) {
        PCB* running_p = pcb_get_by_pid(running_pid);
        if (running_p) {
            if (running_pid != prev_running_pid) {
                fs_log_event("Context Switch: CPU loaded Process %d (%s)", running_pid, running_p->name);
            }
            
            // 3. Simulating Coordination & IPC Messages
            if (strcmp(running_p->name, "Fire Suppression") == 0 && !msg_sent_fire) {
                // Find Ambulance Dispatch process ID dynamically
                int amb_pid = -1;
                for (int i = 0; i < count; i++) {
                    if (strcmp(processes[i]->name, "Ambulance Dispatch") == 0 && processes[i]->state != STATE_TERMINATED) {
                        amb_pid = processes[i]->pid;
                        break;
                    }
                }
                ipc_send(running_pid, amb_pid, "CRITICAL: Ambulance needed at Fire Site 3 immediately!", system_tick_index);
                fs_log_event("IPC Event: Process %d (%s) sent message to Ambulance", running_pid, running_p->name);
                msg_sent_fire = true;
            }
            
            if (strcmp(running_p->name, "Police Coordination") == 0 && !msg_sent_police) {
                ipc_send(running_pid, 0, "Traffic warning: Broad Street blocked for response vehicles.", system_tick_index);
                fs_log_event("IPC Event: Process %d (%s) sent broadcast message", running_pid, running_p->name);
                msg_sent_police = true;
            }
            
            // Check if process just completed (state became TERMINATED in scheduler_tick)
            if (running_p->state == STATE_TERMINATED) {
                fs_log_event("Process %d (%s) Terminated. Release resources & memory.", running_pid, running_p->name);
                memory_free(running_pid);
                deadlock_release_resources(running_pid);
            }
        }
    } else {
        if (prev_running_pid != -1) {
            fs_log_event("CPU Idle: No processes are ready to run.");
        }
    }
    
    system_tick_index++;
    pthread_mutex_unlock(&sim_mutex);
}

// Reset simulation to fresh state
void reset_simulation(void) {
    pthread_mutex_lock(&sim_mutex);
    
    system_tick_index = 0;
    simulation_running = false;
    msg_sent_fire = false;
    msg_sent_police = false;
    
    pcb_init();
    scheduler_init();
    memory_init();
    deadlock_init();
    ipc_init();
    fs_init();
    
    // Seed initial emergency tasks
    // 1. Ambulance Dispatch (Burst: 8s, Mem: 128KB, Max resources: 3 Ambulances, 0 Fire, 1 Police)
    PCB* p1 = pcb_create("Ambulance Dispatch", 2, 8, 128);
    if (p1) {
        deadlock_set_max_claim(p1->pid, 3, 0, 1);
        // Pre-allocate some resources
        deadlock_request_resources(p1->pid, 1, 0, 0); 
    }
    
    // 2. Fire Suppression (Burst: 12s, Mem: 256KB, Max resources: 1 Ambulance, 3 Fire, 0 Police)
    PCB* p2 = pcb_create("Fire Suppression", 1, 12, 256);
    if (p2) {
        deadlock_set_max_claim(p2->pid, 1, 3, 0);
        deadlock_request_resources(p2->pid, 0, 2, 0);
    }
    
    // 3. Police Coordination (Burst: 6s, Mem: 64KB, Max resources: 0 Ambulance, 0 Fire, 4 Police)
    PCB* p3 = pcb_create("Police Coordination", 3, 6, 64);
    if (p3) {
        deadlock_set_max_claim(p3->pid, 0, 0, 4);
        deadlock_request_resources(p3->pid, 0, 0, 2);
    }
    
    fs_log_event("Simulation state reset. Seeded default processes.");
    pthread_mutex_unlock(&sim_mutex);
}

// Background simulation clock loop (ticks at 1Hz)
static void* clock_loop(void* arg) {
    (void)arg;
    while (clock_running) {
        if (simulation_running) {
            step_simulation();
        }
        sleep_ms(1000); // 1 tick per second
    }
    return NULL;
}

int main(void) {
    /* Register signal handlers so Ctrl+C shuts down cleanly */
    signal(SIGINT,  on_signal);
    signal(SIGTERM, on_signal);

    printf("Initializing Mini-OS Simulation Engine...\n");
    reset_simulation();

    clock_running = true;
    if (pthread_create(&clock_thread, NULL, clock_loop, NULL) != 0) {
        printf("Failed to create clock thread.\n");
        return 1;
    }

    int port = 8080;
    server_start(port);

    printf("\n=======================================================\n");
    printf("  Mini-OS GUI Web Server is now running!\n");
    printf("  Open your browser at: http://localhost:%d/\n", port);
    printf("  Press Ctrl+C in this window to stop.\n");
    printf("=======================================================\n\n");

    /* Auto-open browser */
#ifdef _WIN32
    Sleep(500); /* brief pause so server is fully ready */
    system("start http://localhost:8080/");
#elif __APPLE__
    sleep(1);
    system("open http://localhost:8080/");
#else
    sleep(1);
    system("xdg-open http://localhost:8080/ 2>/dev/null || sensible-browser http://localhost:8080/ &");
#endif

    /* Keep running until Ctrl+C — do NOT use getchar() here */
    while (!g_shutdown) {
        sleep_ms(200);
    }

    printf("\nShutting down...\n");
    server_stop();
    clock_running = false;
    pthread_join(clock_thread, NULL);
    printf("Simulation terminated cleanly.\n");
    return 0;
}
