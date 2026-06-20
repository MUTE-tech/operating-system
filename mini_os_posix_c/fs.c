#include "fs.h"
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <pthread.h>

#define LOG_FILE_NAME "system_log.txt"
static pthread_mutex_t fs_mutex = PTHREAD_MUTEX_INITIALIZER;

void fs_init(void) {
    pthread_mutex_lock(&fs_mutex);
    // Open in write mode to clear it at startup
    FILE* f = fopen(LOG_FILE_NAME, "w");
    if (f) {
        fprintf(f, "=== SMART EMERGENCY RESPONSE CENTER OS LOGS ===\n");
        time_t rawtime;
        struct tm * timeinfo;
        time(&rawtime);
        timeinfo = localtime(&rawtime);
        fprintf(f, "System Initialized at: %s", asctime(timeinfo));
        fprintf(f, "===============================================\n\n");
        fclose(f);
    }
    pthread_mutex_unlock(&fs_mutex);
}

void fs_log_event(const char* format, ...) {
    pthread_mutex_lock(&fs_mutex);
    FILE* f = fopen(LOG_FILE_NAME, "a");
    if (f) {
        // Add timestamp
        time_t rawtime;
        struct tm * timeinfo;
        char time_str[9];
        time(&rawtime);
        timeinfo = localtime(&rawtime);
        strftime(time_str, sizeof(time_str), "%H:%M:%S", timeinfo);
        fprintf(f, "[%s] ", time_str);
        
        va_list args;
        va_start(args, format);
        vfprintf(f, format, args);
        va_end(args);
        
        fprintf(f, "\n");
        fclose(f);
    }
    pthread_mutex_unlock(&fs_mutex);
}

int fs_read_log(char* buffer, int max_len) {
    pthread_mutex_lock(&fs_mutex);
    FILE* f = fopen(LOG_FILE_NAME, "r");
    int bytes_read = 0;
    if (f) {
        // Read file contents up to max_len - 1
        bytes_read = fread(buffer, 1, max_len - 1, f);
        buffer[bytes_read] = '\0';
        fclose(f);
    } else {
        buffer[0] = '\0';
    }
    pthread_mutex_unlock(&fs_mutex);
    return bytes_read;
}

void fs_clear_log(void) {
    pthread_mutex_lock(&fs_mutex);
    FILE* f = fopen(LOG_FILE_NAME, "w");
    if (f) {
        fprintf(f, "=== Log cleared ===\n");
        fclose(f);
    }
    pthread_mutex_unlock(&fs_mutex);
}
