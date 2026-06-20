#include "ipc.h"
#include "pcb.h"
#include <string.h>
#include <pthread.h>

static IPCMessage message_pool[MAX_IPC_MESSAGES];
static int message_count = 0;
static pthread_mutex_t ipc_mutex = PTHREAD_MUTEX_INITIALIZER;

void ipc_init(void) {
    pthread_mutex_lock(&ipc_mutex);
    message_count = 0;
    memset(message_pool, 0, sizeof(message_pool));
    pthread_mutex_unlock(&ipc_mutex);
}

void ipc_send(int sender_pid, int receiver_pid, const char* text, int tick) {
    pthread_mutex_lock(&ipc_mutex);
    if (message_count >= MAX_IPC_MESSAGES) {
        // Shift messages to make room (FIFO queue)
        for (int i = 1; i < MAX_IPC_MESSAGES; i++) {
            message_pool[i - 1] = message_pool[i];
        }
        message_count = MAX_IPC_MESSAGES - 1;
    }
    
    int index = message_count++;
    IPCMessage* msg = &message_pool[index];
    
    msg->sender_pid = sender_pid;
    msg->receiver_pid = receiver_pid;
    msg->timestamp = tick;
    strncpy(msg->text, text, sizeof(msg->text) - 1);
    msg->text[sizeof(msg->text) - 1] = '\0';
    
    // Resolve names
    PCB* sender = pcb_get_by_pid(sender_pid);
    if (sender) {
        strncpy(msg->sender_name, sender->name, sizeof(msg->sender_name));
        msg->sender_name[sizeof(msg->sender_name) - 1] = '\0';
    } else {
        strcpy(msg->sender_name, "System/Unknown");
    }
    
    PCB* receiver = pcb_get_by_pid(receiver_pid);
    if (receiver) {
        strncpy(msg->receiver_name, receiver->name, sizeof(msg->receiver_name));
        msg->receiver_name[sizeof(msg->receiver_name) - 1] = '\0';
    } else {
        strcpy(msg->receiver_name, "All/Broadcast");
    }
    
    pthread_mutex_unlock(&ipc_mutex);
}

int ipc_receive(int receiver_pid, IPCMessage* out_messages, int max_msg) {
    pthread_mutex_lock(&ipc_mutex);
    int copied_count = 0;
    for (int i = 0; i < message_count; i++) {
        if (message_pool[i].receiver_pid == receiver_pid && copied_count < max_msg) {
            out_messages[copied_count++] = message_pool[i];
        }
    }
    pthread_mutex_unlock(&ipc_mutex);
    return copied_count;
}

int ipc_get_all(IPCMessage* out_messages, int max_msg) {
    pthread_mutex_lock(&ipc_mutex);
    int count = (message_count < max_msg) ? message_count : max_msg;
    for (int i = 0; i < count; i++) {
        out_messages[i] = message_pool[i];
    }
    pthread_mutex_unlock(&ipc_mutex);
    return count;
}
