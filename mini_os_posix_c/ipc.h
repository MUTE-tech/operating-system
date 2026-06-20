#ifndef IPC_H
#define IPC_H

#define MAX_IPC_MESSAGES 100
#define MSG_TEXT_LEN 128

typedef struct {
    int sender_pid;
    char sender_name[32];
    int receiver_pid;
    char receiver_name[32];
    char text[MSG_TEXT_LEN];
    int timestamp; // system tick index
} IPCMessage;

void ipc_init(void);

// Send message
void ipc_send(int sender_pid, int receiver_pid, const char* text, int tick);

// Receive messages for a process. Returns number of messages copied.
int ipc_receive(int receiver_pid, IPCMessage* out_messages, int max_msg);

// Get all messages sent so far (for UI display)
int ipc_get_all(IPCMessage* out_messages, int max_msg);

#endif // IPC_H
