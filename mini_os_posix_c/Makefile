CC = gcc
CFLAGS = -Wall -Wextra -pthread -g
TARGET = mini_os_sim

OBJS = main.o pcb.o scheduler.o memory.o deadlock.o ipc.o fs.o server.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(TARGET) $(OBJS) system_log.txt
