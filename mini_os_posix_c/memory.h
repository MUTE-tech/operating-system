#ifndef MEMORY_H
#define MEMORY_H

#include "pcb.h"

typedef enum {
    MEM_FIRST_FIT,
    MEM_BEST_FIT,
    MEM_WORST_FIT
} MemoryPolicy;

#define MEMORY_TOTAL_SIZE 1024 // in KB

typedef struct MemBlock {
    int address;
    int size;
    int pid; // -1 if free
    struct MemBlock* next;
} MemBlock;

void memory_init(void);
void memory_set_policy(MemoryPolicy policy);
MemoryPolicy memory_get_policy(void);
const char* memory_get_policy_name(void);

// Tries to allocate memory for a process. Returns address if successful, -1 otherwise.
int memory_allocate(int pid, int size);

// Frees memory allocated to a process.
void memory_free(int pid);

// Get visual map of memory blocks. Returns number of blocks written.
int memory_get_blocks(MemBlock* out_array, int max_blocks);

// Get metrics
int memory_get_used(void);
int memory_get_free(void);
double memory_get_fragmentation(void); // external fragmentation ratio

#endif // MEMORY_H
