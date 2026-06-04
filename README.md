# Multithreaded Syscall Simulation (IPC + Threads)

## Overview

This project is a Windows-based C simulation of an operating system kernel that supports **multiple concurrent clients** using **threads, named pipes, and synchronization primitives**.

The system models how a kernel manages multiple processes by assigning each client its own thread, handling requests concurrently, and safely managing shared resources using mutexes. Each client can issue simulated system calls that are dispatched through a **function pointer jump table**, similar to real OS syscall handling.

The design also implements a **two-phase communication model**:
1. A manager pipe used to request access or shut down the server
2. A client-specific pipe used for syscall execution

---

## Features

### Kernel (Server) Features

- Handles multiple clients concurrently using threads
- Limits active clients using a fixed-size CDB table
- Uses named pipes for IPC communication
- Implements syscall dispatch via function pointer jump table
- Synchronizes shared resources with mutexes
- Supports graceful thread cleanup and shutdown
- Two-level pipe system:
  - Manager pipe (connection control)
  - Client pipes (syscall execution)

### Client (User) Features

- Connects to server via manager pipe
- Requests access to a dedicated client pipe
- Sends syscall requests to kernel
- Receives and displays responses
- Menu-driven interface for syscall operations
- Supports repeated interactive sessions

---

## How the System Works

1. Server starts and initializes client table and synchronization objects.
2. Client connects to the **manager pipe**.
3. Client requests access (function code 10).
4. Server assigns a client slot and spawns a thread.
5. Server returns a unique client pipe name.
6. Client connects to its dedicated pipe.
7. Client sends syscall requests (0–7).
8. Server thread processes requests concurrently.
9. Jump table dispatches syscall to correct handler.
10. Response is returned to the client.

---

## System Call Table

| Code |        Operation         |
|------|--------------------------|
| 0 | Exit Thread                 |
| 1 | Get System Time             |
| 2 | Get Random Number           |
| 3 | Square a Number             |
| 4 | Convert String to Uppercase |
| 5 | Get Thread Info             |
| 6 | Get Thread Data             |
| 7 | Set Thread Data             |

---

## Architecture

### Multi-Threaded Server Model

Each client is assigned:
- A dedicated thread
- A dedicated named pipe
- A unique client ID
- A private data field

This simulates real OS process isolation and scheduling.

---

### Jump Table Dispatch System

Syscalls are handled using a function pointer table:

- Eliminates large switch statements
- Enables modular syscall design
- Mimics real kernel syscall tables

---

### Synchronization

A global mutex protects:
- Random number generation
- Shared client table (CDB)
- Thread-safe updates to client data

---

## Interprocess Communication (IPC)

### Manager Pipe

Used for: 
- Requesting access to the system
- Receiving assigned client pipe name
- Shutting down the server

## Client Pipes

Used for:
* Syscall execution
* Per-client communication
* Thread-specific operations

---

## Thread Model

Each client thread:

* Creates its own pipe
* Waits for client connection
* Processes requests in a loop
* Handles disconnects and shutdown signals
* Cleans up resources on exit

---

## How to Compile

### Server (Kernel)

```bash
cl multisys_kernel.c
```

### Client (User)

```bash
cl multisys_user.c
```

---

## Author

Brady Mills
