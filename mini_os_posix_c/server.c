#include "server.h"
#include "pcb.h"
#include "scheduler.h"
#include "memory.h"
#include "deadlock.h"
#include "ipc.h"
#include "fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <stdbool.h>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef int socklen_t;
    #define close_socket closesocket
    #pragma comment(lib, "ws2_32.lib")
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <unistd.h>
    #include <arpa/inet.h>
    #include <sys/time.h>
    #define close_socket close
    typedef int SOCKET;
    #define INVALID_SOCKET -1
    #define SOCKET_ERROR   -1
#endif

/* ---- externals from main.c ---- */
extern int  system_tick_index;
extern bool simulation_running;
extern void step_simulation(void);
extern void reset_simulation(void);

static SOCKET   server_fd      = INVALID_SOCKET;
static bool     server_running = false;
static pthread_t server_thread;

/* ================================================================
   HELPERS
   ================================================================ */

/* Set a receive timeout (ms) on a socket */
static void set_recv_timeout(SOCKET fd, int ms) {
#ifdef _WIN32
    DWORD tv = (DWORD)ms;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof(tv));
#else
    struct timeval tv;
    tv.tv_sec  = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof(tv));
#endif
}

/* Read the FULL HTTP request (headers + body) into buf.
   Returns total bytes in buf, or -1 on error. */
static int recv_full_request(SOCKET fd, char* buf, int buf_max) {
    int total = 0;
    /* Read until we have at least the blank line ending headers */
    while (total < buf_max - 1) {
        int n = recv(fd, buf + total, buf_max - 1 - total, 0);
        if (n <= 0) break;
        total += n;
        buf[total] = '\0';

        /* Look for end-of-headers marker */
        char* hdr_end = strstr(buf, "\r\n\r\n");
        if (!hdr_end) continue;   /* Headers not complete yet */

        /* Headers are complete. Check Content-Length for a body. */
        char* cl_hdr = strstr(buf, "Content-Length:");
        if (!cl_hdr) cl_hdr = strstr(buf, "content-length:");
        if (!cl_hdr) break;       /* No body expected */

        int content_length = atoi(cl_hdr + 15);
        if (content_length <= 0) break;

        /* How many body bytes do we already have? */
        int header_len = (int)(hdr_end - buf) + 4; /* 4 = "\r\n\r\n" */
        int body_have  = total - header_len;

        /* Keep reading until we have all the body */
        while (body_have < content_length && total < buf_max - 1) {
            n = recv(fd, buf + total, buf_max - 1 - total, 0);
            if (n <= 0) break;
            total    += n;
            body_have += n;
            buf[total] = '\0';
        }
        break;
    }
    buf[total] = '\0';
    return total;
}

/* CORS + common response headers appended to every reply */
static const char* CORS_HEADERS =
    "Access-Control-Allow-Origin: *\r\n"
    "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
    "Access-Control-Allow-Headers: Content-Type\r\n"
    "Connection: close\r\n";

static void send_response(SOCKET fd, int code, const char* content_type,
                          const char* body, int body_len) {
    char headers[512];
    const char* status_text = (code == 200) ? "OK" : (code == 404) ? "Not Found" : "Error";
    int hlen = snprintf(headers, sizeof(headers),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %d\r\n"
        "%s\r\n",
        code, status_text, content_type, body_len, CORS_HEADERS);
    send(fd, headers, hlen, 0);
    if (body && body_len > 0)
        send(fd, body, body_len, 0);
}

/* Extract a URL-encoded parameter from a query / body string */
static void get_param(const char* src, const char* key, char* out, int max_out) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "%s=", key);
    const char* p = strstr(src, pattern);
    out[0] = '\0';
    if (!p) return;
    p += strlen(pattern);
    int len = 0;
    while (*p && *p != '&' && *p != ' ' && *p != '\r' && *p != '\n' && len < max_out - 1) {
        if (*p == '+') { out[len++] = ' '; p++; }
        else if (*p == '%' && *(p+1) && *(p+2)) {
            char hex[3] = { *(p+1), *(p+2), '\0' };
            out[len++] = (char)strtol(hex, NULL, 16);
            p += 3;
        } else { out[len++] = *p++; }
    }
    out[len] = '\0';
}

/* ================================================================
   STATIC FILE SERVING
   ================================================================ */
static void serve_file(SOCKET fd, const char* path, const char* ctype) {
    FILE* f = fopen(path, "rb");
    if (!f) { send_response(fd, 404, "text/plain", "Not Found", 9); return; }

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);

    char headers[512];
    int hlen = snprintf(headers, sizeof(headers),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %ld\r\n"
        "%s\r\n", ctype, sz, CORS_HEADERS);
    send(fd, headers, hlen, 0);

    char chunk[8192];
    int  rb;
    while ((rb = (int)fread(chunk, 1, sizeof(chunk), f)) > 0)
        send(fd, chunk, rb, 0);
    fclose(f);
}

/* ================================================================
   API: GET /api/status  — build full JSON snapshot
   ================================================================ */
static void api_status(SOCKET fd) {
    int json_max = 128 * 1024;
    char* json = (char*)malloc(json_max);
    if (!json) { send_response(fd, 500, "text/plain", "OOM", 3); return; }

    int off = 0;

    PCB* procs[MAX_PROCESSES];
    int  pcnt = pcb_get_all(procs);

    MemBlock mblocks[128];
    int      mcnt = memory_get_blocks(mblocks, 128);

    IPCMessage imsgs[MAX_IPC_MESSAGES];
    int        icnt = ipc_get_all(imsgs, MAX_IPC_MESSAGES);

    int  avail[NUM_RESOURCES];
    deadlock_get_available(avail);

    int  safe_seq[MAX_PROCESSES];
    int  seq_len = 0;
    bool is_safe = deadlock_check_safety(safe_seq, &seq_len);

    char seq_str[512] = "";
    if (is_safe && seq_len > 0) {
        for (int i = 0; i < seq_len; i++) {
            char tmp[24];
            snprintf(tmp, sizeof(tmp), "%d%s", safe_seq[i],
                     (i == seq_len - 1) ? "" : " -> ");
            strncat(seq_str, tmp, sizeof(seq_str) - strlen(seq_str) - 1);
        }
    } else {
        strcpy(seq_str, "None / Deadlock Danger");
    }

    char logbuf[8192] = "";
    fs_read_log(logbuf, sizeof(logbuf));

    /* --- build JSON --- */
    off += snprintf(json+off, json_max-off, "{\n");
    off += snprintf(json+off, json_max-off,
        "  \"tick\": %d,\n"
        "  \"simulation_running\": %s,\n"
        "  \"scheduler\": \"%s\",\n"
        "  \"scheduler_code\": %d,\n"
        "  \"quantum\": %d,\n"
        "  \"memory_policy\": \"%s\",\n"
        "  \"memory_policy_code\": %d,\n"
        "  \"cpu_utilization\": %.2f,\n"
        "  \"avg_waiting_time\": %.2f,\n"
        "  \"avg_turnaround_time\": %.2f,\n"
        "  \"memory_used\": %d,\n"
        "  \"memory_free\": %d,\n"
        "  \"memory_fragmentation\": %.2f,\n"
        "  \"safe_state\": %s,\n"
        "  \"safe_sequence\": \"%s\",\n"
        "  \"available_resources\": [%d, %d, %d],\n",
        system_tick_index,
        simulation_running ? "true" : "false",
        scheduler_get_algo_name(),
        (int)scheduler_get_algorithm(),
        scheduler_get_quantum(),
        memory_get_policy_name(),
        (int)memory_get_policy(),
        scheduler_get_cpu_utilization(),
        scheduler_get_avg_waiting_time(),
        scheduler_get_avg_turnaround_time(),
        memory_get_used(),
        memory_get_free(),
        memory_get_fragmentation(),
        is_safe ? "true" : "false",
        seq_str,
        avail[0], avail[1], avail[2]);

    /* processes */
    off += snprintf(json+off, json_max-off, "  \"processes\": [\n");
    for (int i = 0; i < pcnt; i++) {
        PCB* p = procs[i];
        int alloc[NUM_RESOURCES], maxr[NUM_RESOURCES], need[NUM_RESOURCES];
        deadlock_get_process_resources(p->pid, alloc, maxr, need);
        const char* st =
            p->state == STATE_NEW        ? "NEW" :
            p->state == STATE_READY      ? "READY" :
            p->state == STATE_RUNNING    ? "RUNNING" :
            p->state == STATE_WAITING    ? "WAITING" :
            p->state == STATE_TERMINATED ? "TERMINATED" : "UNKNOWN";
        off += snprintf(json+off, json_max-off,
            "    {\"pid\":%d,\"name\":\"%s\",\"state\":\"%s\","
            "\"priority\":%d,\"burst_time\":%d,\"remaining_time\":%d,"
            "\"memory_size\":%d,\"memory_address\":%d,"
            "\"alloc\":[%d,%d,%d],\"req\":[%d,%d,%d],\"max\":[%d,%d,%d],"
            "\"waiting_time\":%d,\"turnaround_time\":%d}%s\n",
            p->pid, p->name, st,
            p->priority, p->burst_time, p->remaining_time,
            p->memory_size, p->memory_address,
            alloc[0],alloc[1],alloc[2],
            p->resources_requested[0],p->resources_requested[1],p->resources_requested[2],
            maxr[0],maxr[1],maxr[2],
            p->waiting_time, p->turnaround_time,
            (i == pcnt-1) ? "" : ",");
    }
    off += snprintf(json+off, json_max-off, "  ],\n");

    /* memory blocks */
    off += snprintf(json+off, json_max-off, "  \"memory_blocks\": [\n");
    for (int i = 0; i < mcnt; i++) {
        off += snprintf(json+off, json_max-off,
            "    {\"address\":%d,\"size\":%d,\"pid\":%d}%s\n",
            mblocks[i].address, mblocks[i].size, mblocks[i].pid,
            (i == mcnt-1) ? "" : ",");
    }
    off += snprintf(json+off, json_max-off, "  ],\n");

    /* ipc messages */
    off += snprintf(json+off, json_max-off, "  \"ipc_messages\": [\n");
    for (int i = 0; i < icnt; i++) {
        off += snprintf(json+off, json_max-off,
            "    {\"sender\":\"%s\",\"receiver\":\"%s\",\"text\":\"%s\",\"tick\":%d}%s\n",
            imsgs[i].sender_name, imsgs[i].receiver_name,
            imsgs[i].text, imsgs[i].timestamp,
            (i == icnt-1) ? "" : ",");
    }
    off += snprintf(json+off, json_max-off, "  ],\n");

    /* logs — escape for JSON */
    off += snprintf(json+off, json_max-off, "  \"logs\": \"");
    for (char* lp = logbuf; *lp && off < json_max - 10; lp++) {
        if      (*lp == '\n') { json[off++]='\\'; json[off++]='n'; }
        else if (*lp == '\r') { /* skip */ }
        else if (*lp == '"')  { json[off++]='\\'; json[off++]='"'; }
        else if (*lp == '\\') { json[off++]='\\'; json[off++]='\\'; }
        else json[off++] = *lp;
    }
    off += snprintf(json+off, json_max-off, "\"\n}");

    send_response(fd, 200, "application/json", json, off);
    free(json);
}

/* ================================================================
   CLIENT HANDLER
   ================================================================ */
static void handle_client(SOCKET fd) {
    /* Apply a 10-second timeout on THIS client socket */
    set_recv_timeout(fd, 10000);

    char buf[16384];
    memset(buf, 0, sizeof(buf));

    int n = recv_full_request(fd, buf, sizeof(buf));
    if (n <= 0) { close_socket(fd); return; }

    /* Parse method + path */
    char method[16] = {0}, path[256] = {0};
    sscanf(buf, "%15s %255s", method, path);

    /* Locate body (after \r\n\r\n) */
    const char* body = "";
    char* body_start = strstr(buf, "\r\n\r\n");
    if (body_start) body = body_start + 4;

    /* ---- OPTIONS (CORS preflight) ---- */
    if (strcmp(method, "OPTIONS") == 0) {
        send_response(fd, 200, "text/plain", "", 0);
        close_socket(fd);
        return;
    }

    /* ---- GET ---- */
    if (strcmp(method, "GET") == 0) {
        if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)
            serve_file(fd, "gui/index.html", "text/html");
        else if (strcmp(path, "/style.css") == 0)
            serve_file(fd, "gui/style.css", "text/css");
        else if (strcmp(path, "/app.js") == 0)
            serve_file(fd, "gui/app.js", "application/javascript");
        else if (strcmp(path, "/api/status") == 0)
            api_status(fd);
        else
            send_response(fd, 404, "text/plain", "Not Found", 9);
        close_socket(fd);
        return;
    }

    /* ---- POST ---- */
    if (strcmp(method, "POST") == 0) {

        /* /api/create_process */
        if (strcmp(path, "/api/create_process") == 0) {
            char name[64]={0}, pri[8]={0}, burst[8]={0}, mem[8]={0};
            char r0[8]={0}, r1[8]={0}, r2[8]={0};
            get_param(body,"name",name,sizeof(name));
            get_param(body,"priority",pri,sizeof(pri));
            get_param(body,"burst_time",burst,sizeof(burst));
            get_param(body,"memory_size",mem,sizeof(mem));
            get_param(body,"max_amb",r0,sizeof(r0));
            get_param(body,"max_fire",r1,sizeof(r1));
            get_param(body,"max_pol",r2,sizeof(r2));

            if (strlen(name) > 0 && atoi(pri) >= 1 && atoi(burst) >= 1 && atoi(mem) >= 1) {
                PCB* p = pcb_create(name, atoi(pri), atoi(burst), atoi(mem));
                if (p) {
                    deadlock_set_max_claim(p->pid, atoi(r0), atoi(r1), atoi(r2));
                    fs_log_event("Process %d Created: '%s' [P%d Burst:%d Mem:%dKB MaxClaim:{%s,%s,%s}]",
                        p->pid, p->name, p->priority, p->burst_time, p->memory_size, r0, r1, r2);
                    send_response(fd, 200, "text/plain", "OK", 2);
                } else {
                    send_response(fd, 500, "text/plain", "Process limit reached", 21);
                }
            } else {
                send_response(fd, 400, "text/plain", "Invalid inputs", 14);
            }
        }

        /* /api/set_scheduler */
        else if (strcmp(path, "/api/set_scheduler") == 0) {
            char algo[8]={0}, q[8]={0};
            get_param(body,"algorithm",algo,sizeof(algo));
            get_param(body,"quantum",q,sizeof(q));
            scheduler_set_algorithm((SchedulerAlgorithm)atoi(algo));
            if (atoi(q) > 0) scheduler_set_quantum(atoi(q));
            fs_log_event("Scheduler => %s [Quantum:%s]", scheduler_get_algo_name(), q);
            send_response(fd, 200, "text/plain", "OK", 2);
        }

        /* /api/set_memory_policy */
        else if (strcmp(path, "/api/set_memory_policy") == 0) {
            char pol[8]={0};
            get_param(body,"policy",pol,sizeof(pol));
            memory_set_policy((MemoryPolicy)atoi(pol));
            fs_log_event("Memory policy => %s", memory_get_policy_name());
            send_response(fd, 200, "text/plain", "OK", 2);
        }

        /* /api/request_resources */
        else if (strcmp(path, "/api/request_resources") == 0) {
            char pid_s[8]={0}, r0[8]={0}, r1[8]={0}, r2[8]={0}, force[8]={0};
            get_param(body,"pid",pid_s,sizeof(pid_s));
            get_param(body,"r0",r0,sizeof(r0));
            get_param(body,"r1",r1,sizeof(r1));
            get_param(body,"r2",r2,sizeof(r2));
            get_param(body,"force",force,sizeof(force));

            int pid = atoi(pid_s);
            PCB* p  = pcb_get_by_pid(pid);
            if (!p) {
                send_response(fd, 404, "text/plain", "Process not found", 17);
            } else if (strcmp(force,"true") == 0) {
                deadlock_force_allocate(pid, atoi(r0), atoi(r1), atoi(r2));
                fs_log_event("FORCED allocation {%s,%s,%s} -> PID %d (%s)", r0,r1,r2,pid,p->name);
                send_response(fd, 200, "text/plain", "FORCED_ALLOCATED", 16);
            } else {
                bool safe = deadlock_request_resources(pid, atoi(r0), atoi(r1), atoi(r2));
                if (safe) {
                    fs_log_event("Banker SAFE: allocated {%s,%s,%s} -> PID %d (%s)", r0,r1,r2,pid,p->name);
                    send_response(fd, 200, "text/plain", "ALLOCATED", 9);
                } else {
                    fs_log_event("Banker UNSAFE: blocked {%s,%s,%s} for PID %d (%s) -> WAITING", r0,r1,r2,pid,p->name);
                    send_response(fd, 200, "text/plain", "DENIED", 6);
                }
            }
        }

        /* /api/control */
        else if (strcmp(path, "/api/control") == 0) {
            char action[16]={0};
            get_param(body,"action",action,sizeof(action));
            if      (strcmp(action,"play")  == 0) { simulation_running = true;  fs_log_event("Simulation RESUMED."); }
            else if (strcmp(action,"pause") == 0) { simulation_running = false; fs_log_event("Simulation PAUSED."); }
            else if (strcmp(action,"step")  == 0) { step_simulation(); }
            else if (strcmp(action,"reset") == 0) { reset_simulation(); }
            send_response(fd, 200, "text/plain", "OK", 2);
        }

        else {
            send_response(fd, 404, "text/plain", "Unknown endpoint", 16);
        }

        close_socket(fd);
        return;
    }

    /* Anything else */
    send_response(fd, 404, "text/plain", "Not Found", 9);
    close_socket(fd);
}

/* ================================================================
   SERVER THREAD — one detached thread per accepted connection
   ================================================================ */
static void* client_thread_fn(void* arg) {
    handle_client((SOCKET)(size_t)arg);
    return NULL;
}

static void* server_loop(void* arg) {
    (void)arg;
    while (server_running) {
        struct sockaddr_in ca;
        socklen_t cal = sizeof(ca);
        SOCKET cfd = accept(server_fd, (struct sockaddr*)&ca, &cal);
        if (cfd == INVALID_SOCKET) {
            if (!server_running) break;
            continue;
        }
        pthread_t t;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_create(&t, &attr, client_thread_fn, (void*)(size_t)cfd);
        pthread_attr_destroy(&attr);
    }
    return NULL;
}

/* ================================================================
   PUBLIC API
   ================================================================ */
void server_start(int port) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed.\n"); return;
    }
#endif
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCKET) { perror("socket"); return; }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family      = AF_INET;
    sa.sin_addr.s_addr = INADDR_ANY;
    sa.sin_port        = htons((unsigned short)port);

    if (bind(server_fd, (struct sockaddr*)&sa, sizeof(sa)) == SOCKET_ERROR) {
        perror("bind"); close_socket(server_fd); return;
    }
    if (listen(server_fd, 64) == SOCKET_ERROR) {
        perror("listen"); close_socket(server_fd); return;
    }

    server_running = true;
    printf("[Server] Listening on http://localhost:%d/\n", port);
    pthread_create(&server_thread, NULL, server_loop, NULL);
}

void server_stop(void) {
    if (!server_running) return;
    server_running = false;
    close_socket(server_fd);
    pthread_join(server_thread, NULL);
#ifdef _WIN32
    WSACleanup();
#endif
    printf("[Server] Stopped.\n");
}
