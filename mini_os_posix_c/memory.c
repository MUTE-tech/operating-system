#include "memory.h"
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>

static MemBlock* head = NULL;
static MemoryPolicy active_policy = MEM_FIRST_FIT;
static pthread_mutex_t mem_mutex = PTHREAD_MUTEX_INITIALIZER;

static MemBlock* create_node(int address, int size, int pid) {
    MemBlock* node = (MemBlock*)malloc(sizeof(MemBlock));
    if (node) {
        node->address = address;
        node->size = size;
        node->pid = pid;
        node->next = NULL;
    }
    return node;
}

void memory_init(void) {
    pthread_mutex_lock(&mem_mutex);
    // Free existing memory list
    MemBlock* curr = head;
    while (curr) {
        MemBlock* temp = curr;
        curr = curr->next;
        free(temp);
    }
    // Initialize single 1024KB free block
    head = create_node(0, MEMORY_TOTAL_SIZE, -1);
    active_policy = MEM_FIRST_FIT;
    pthread_mutex_unlock(&mem_mutex);
}

void memory_set_policy(MemoryPolicy policy) {
    pthread_mutex_lock(&mem_mutex);
    active_policy = policy;
    pthread_mutex_unlock(&mem_mutex);
}

MemoryPolicy memory_get_policy(void) {
    MemoryPolicy result;
    pthread_mutex_lock(&mem_mutex);
    result = active_policy;
    pthread_mutex_unlock(&mem_mutex);
    return result;
}

const char* memory_get_policy_name(void) {
    switch (memory_get_policy()) {
        case MEM_FIRST_FIT: return "First Fit";
        case MEM_BEST_FIT: return "Best Fit";
        case MEM_WORST_FIT: return "Worst Fit";
        default: return "Unknown";
    }
}

int memory_allocate(int pid, int size) {
    pthread_mutex_lock(&mem_mutex);
    MemBlock* target = NULL;
    
    if (active_policy == MEM_FIRST_FIT) {
        MemBlock* curr = head;
        while (curr) {
            if (curr->pid == -1 && curr->size >= size) {
                target = curr;
                break;
            }
            curr = curr->next;
        }
    } 
    else if (active_policy == MEM_BEST_FIT) {
        MemBlock* curr = head;
        int min_diff = 999999;
        while (curr) {
            if (curr->pid == -1 && curr->size >= size) {
                int diff = curr->size - size;
                if (diff < min_diff) {
                    min_diff = diff;
                    target = curr;
                }
            }
            curr = curr->next;
        }
    } 
    else if (active_policy == MEM_WORST_FIT) {
        MemBlock* curr = head;
        int max_diff = -1;
        while (curr) {
            if (curr->pid == -1 && curr->size >= size) {
                int diff = curr->size - size;
                if (diff > max_diff) {
                    max_diff = diff;
                    target = curr;
                }
            }
            curr = curr->next;
        }
    }
    
    if (target) {
        if (target->size > size) {
            // Split block
            MemBlock* next_block = create_node(target->address + size, target->size - size, -1);
            next_block->next = target->next;
            target->size = size;
            target->pid = pid;
            target->next = next_block;
        } else {
            // Exact fit
            target->pid = pid;
        }
        int allocated_addr = target->address;
        pthread_mutex_unlock(&mem_mutex);
        return allocated_addr;
    }
    
    pthread_mutex_unlock(&mem_mutex);
    return -1; // Allocation failed
}

static void coalesce_free_blocks(void) {
    MemBlock* curr = head;
    while (curr && curr->next) {
        if (curr->pid == -1 && curr->next->pid == -1) {
            MemBlock* temp = curr->next;
            curr->size += temp->size;
            curr->next = temp->next;
            free(temp);
        } else {
            curr = curr->next;
        }
    }
}

void memory_free(int pid) {
    pthread_mutex_lock(&mem_mutex);
    MemBlock* curr = head;
    while (curr) {
        if (curr->pid == pid) {
            curr->pid = -1;
        }
        curr = curr->next;
    }
    coalesce_free_blocks();
    pthread_mutex_unlock(&mem_mutex);
}

int memory_get_blocks(MemBlock* out_array, int max_blocks) {
    pthread_mutex_lock(&mem_mutex);
    MemBlock* curr = head;
    int count = 0;
    while (curr && count < max_blocks) {
        out_array[count] = *curr;
        out_array[count].next = NULL; // Clear pointer for safety
        count++;
        curr = curr->next;
    }
    pthread_mutex_unlock(&mem_mutex);
    return count;
}

int memory_get_used(void) {
    pthread_mutex_lock(&mem_mutex);
    MemBlock* curr = head;
    int used = 0;
    while (curr) {
        if (curr->pid != -1) {
            used += curr->size;
        }
        curr = curr->next;
    }
    pthread_mutex_unlock(&mem_mutex);
    return used;
}

int memory_get_free(void) {
    pthread_mutex_lock(&mem_mutex);
    MemBlock* curr = head;
    int free_mem = 0;
    while (curr) {
        if (curr->pid == -1) {
            free_mem += curr->size;
        }
        curr = curr->next;
    }
    pthread_mutex_unlock(&mem_mutex);
    return free_mem;
}

double memory_get_fragmentation(void) {
    pthread_mutex_lock(&mem_mutex);
    MemBlock* curr = head;
    int total_free = 0;
    int max_free_block = 0;
    while (curr) {
        if (curr->pid == -1) {
            total_free += curr->size;
            if (curr->size > max_free_block) {
                max_free_block = curr->size;
            }
        }
        curr = curr->next;
    }
    pthread_mutex_unlock(&mem_mutex);
    
    if (total_free == 0) return 0.0;
    // Fragmentation = Percentage of free memory that is not in the largest contiguous block
    return (1.0 - ((double)max_free_block / total_free)) * 100.0;
}
