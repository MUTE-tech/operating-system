# Smart Emergency Response Center (SERC) - Mini OS GUI Simulator

A pure C simulation of a lightweight embedded operating system for a Smart Emergency Response Center (SERC), demonstrating core OS design concepts (Process Management, CPU Scheduling, Memory Partitioning, Banker's Deadlock Avoidance, Inter-Process Communication, and File System Logging) with a premium glassmorphic Web GUI.

## OS Subsystems Implemented

1. **Process Management & PCB**: Thread-safe process creation, execution, suspension, and termination with states (`NEW`, `READY`, `RUNNING`, `WAITING`, `TERMINATED`) maintained in a Process Control Block (PCB).
2. **CPU Scheduling**: Live scheduling with four algorithms: First Come First Serve (FCFS), Shortest Remaining Time First (SJF Preemptive), Priority Preemptive, and Round Robin (RR). Tracks Waiting Time, Turnaround Time, and CPU Utilization.
3. **Memory Management**: Allocation of a 1024KB partition memory map using First Fit, Best Fit, and Worst Fit policies. Tracks allocation offsets, block sizes, and external fragmentation.
4. **Deadlock Avoidance (Banker's Algorithm)**: Monitors available and allocated emergency resources (Ambulances, Fire Trucks, Police Cars). Evaluates safety states, details execution paths, blocks unsafe allocations, and includes a "Force Request" mode to inject deadlocks and demonstrate detection.
5. **IPC (Inter-Process Communication)**: Shared message queue bus coordinating dispatch processes (e.g. fire process sending ambulance request alerts).
6. **File Logging**: Standard POSIX file operations logging scheduler events, allocations, safety evaluations, and warnings to `system_log.txt`.

---

## Folder Structure

```
mini_os_posix_c/
├── main.c           # Simulation clock loop and initializer
├── server.h / .c    # Custom C TCP server serving HTTP files and JSON API
├── pcb.h / .c       # PCB state management
├── scheduler.h / .c # FCFS, SJF, Priority, and Round Robin implementations
├── memory.h / .c    # First Fit, Best Fit, Worst Fit partition manager
├── deadlock.h / .c  # Banker's safety state checking
├── ipc.h / .c       # Message queue system
├── fs.h / .c        # File log tracking
├── Makefile         # Build rules for Linux/Unix systems
├── build.bat        # Build rules for Windows (MinGW or MSVC)
└── gui/             # Frontend GUI Assets
    ├── index.html   # Glassmorphic layout
    ├── style.css    # Responsive styles and neon metrics
    └── app.js       # JSON poller, dynamic layout rendering, and AJAX calls
```

---

## Build and Run Instructions

### 1. On Linux / UNIX / macOS
Open a terminal in the project directory:

```bash
# Compile using GCC and Make
make

# Run the simulator
./mini_os_sim
```

### 2. On Windows
Open a Command Prompt or Developer Command Prompt for Visual Studio in the project directory:

```cmd
# Run compile script (automatically detects GCC/MinGW or MSVC cl.exe)
build.bat

# Run the simulator
mini_os_sim.exe
```

---

## Accessing the GUI
Once the simulator binary runs, it will print:
`HTTP Server listening on http://localhost:8080/`

It will automatically attempt to open the dashboard in your default web browser. If it does not, manually navigate to `http://localhost:8080/` in Chrome, Firefox, Edge, or Safari.
