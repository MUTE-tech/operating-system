#ifndef FS_H
#define FS_H

void fs_init(void);

// Appends a line to the system log file.
void fs_log_event(const char* format, ...);

// Reads the contents of the log file into a buffer. Returns bytes read.
int fs_read_log(char* buffer, int max_len);

// Clears the log file
void fs_clear_log(void);

#endif // FS_H
