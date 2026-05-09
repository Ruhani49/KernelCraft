# OS Scheduler

A **discrete-event operating-system simulator** written in C. It models **CPU scheduling** (Phase 1) and **demand-paged memory with NRU replacement** on the **Round Robin** path (Phase 2). A **process generator** injects workloads at simulated arrival times; a **scheduler** coordinates real child processes that consume CPU time in lockstep with a global **emulated clock**.

---

## Features

| Area | Description |
|------|-------------|
| **Scheduling** | **HPF** (preemptive highest-priority-first), **Round Robin** (quantum + context-switch overhead), **Two-CPU FCFS** with optional load balancing / steal logic |
| **Memory (RR only)** | **MMU**: 512-byte RAM, 16-byte pages (32 frames), per-process page tables, **demand paging**, **NRU** eviction, **R/M** bits with periodic **R** clear every **K** quanta |
| **IPC** | System V **message queues**, **shared memory** for the clock, **semaphores** for process–scheduler synchronization |
| **Outputs** | `scheduler.log` (process lifecycle), `memory.log` (paging events), `scheduler.perf` (aggregate metrics where enabled) |

---

## Requirements

- **Linux** (or **WSL2** on Windows). The project uses POSIX APIs: `fork`, `execl`, `msgsnd` / `msgrcv`, `shmget` / `shmat`, `semget` / `semop`, signals.
- **GCC** (or another C99 compiler with the same headers and libraries).

> **Clock binary:** `process_generator.c` expects a working **`./clk.out`** in the project directory. This repository does not ship `clk.c`; use the clock module supplied with your course materials or build it separately so `clk.out` exists next to the other binaries.

---

## Repository layout

| Path | Role |
|------|------|
| `process_generator.c` | Reads `processes.txt`, prompts for algorithm parameters, starts clock + scheduler, dispatches arrivals |
| `scheduler.c` | Scheduler entry point; routes to HPF / RR / Two-CPU |
| `HPF.c`, `RR.c`, `TwoCPU.c` | Algorithm implementations |
| `MMU.c`, `MMU.h` | Physical frames, page tables, faults, NRU, `memory.log` |
| `queue.c`, `hash_table.c` | Ready queues and PCB lookup |
| `process.c` | Worker for **HPF** (and shared `enqueuePCB` path): CPU burst only |
| `processRR.c` | Worker for **RR + paging**: CPU burst + `requests_<id>.txt` memory traffic |
| `headers.h`, `headers.c` | Shared types, clock helpers, IPC helpers |
| `processes.txt` | Workload definition (see below) |
| `requests_<id>.txt` | Per-process memory trace for RR (see below) |

---

## Build

A `Makefile` is provided. From the repository root:

```bash
make            # build all simulator binaries
make clean      # remove build artifacts
make run        # build then launch the process generator (needs clk.out)
```

This produces `process_generator.out`, `scheduler.out`, `process.out`, and `processRR.out`.

Ensure **`clk.out`** is present and executable in the same directory (see Requirements).

<details>
<summary>Manual build (without make)</summary>

```bash
gcc -std=gnu99 -Wall -Wextra -O2 -o process_generator.out process_generator.c headers.c

gcc -std=gnu99 -Wall -Wextra -O2 -o scheduler.out \
  scheduler.c HPF.c RR.c TwoCPU.c queue.c hash_table.c MMU.c headers.c -lm

gcc -std=gnu99 -Wall -Wextra -O2 -o process.out process.c headers.c

gcc -std=gnu99 -Wall -Wextra -O2 -o processRR.out processRR.c headers.c
```

</details>

---

## Run

1. Place **`processes.txt`** in the working directory (default name is fixed in `process_generator.h` as `INPUT_FILE`).
2. For **Round Robin with paging**, add **`requests_<id>.txt`** for each process id that will run under RR (e.g. `requests_1.txt` for process `1`).
3. From that directory:

```bash
./process_generator.out
```

Follow the prompts:

- **1** - HPF  
- **2** - RR (you will be asked for **quantum** and **clearance quantum** *K* for NRU **R**-bit clearing)  
- **3** - Two-CPU FCFS (asks for **N** and **M** steal parameters)

The generator starts **`clk.out`** and **`scheduler.out`**, then sends process messages when `getClk()` reaches each arrival time.

---

## Input: `processes.txt`

- Lines starting with **`#`** are comments (ignored by the generator’s counter; the reader skips blank/comment-like lines).
- Each data line is six integers (whitespace-separated):

```text
<id> <arrival_time> <run_time> <priority> <base> <limit>
```

| Field | Meaning |
|-------|---------|
| `id` | Process identifier (used for `requests_<id>.txt` under RR) |
| `arrival_time` | Simulated arrival (generator dispatches when clock ≥ this) |
| `run_time` | Total CPU burst |
| `priority` | Used by **HPF** (lower numeric value = higher priority in this codebase) |
| `base` | Starting **disk page number** of the process image (Phase 2) |
| `limit` | Number of **virtual pages** for the process (Phase 2) |

Processes should be **ordered by non-decreasing arrival time** (as assumed by the assignment and the dispatch loop).

---

## Input: `requests_<id>.txt` (RR + paging)

Used only by **`processRR.out`**. Each non-comment line:

```text
<time> <address> <op>
```

| Field | Meaning |
|-------|---------|
| `time` | **CPU time consumed since the process first started** (not global clock time) |
| `address` | Virtual address (parsed with `strtol(..., 0)` - hex/binary-style strings supported) |
| `op` | `r` (read) or `w` (write) |

Comment lines start with **`#`**.

---

## Output files

| File | Content |
|------|---------|
| `scheduler.log` | Process state transitions and related scheduling events |
| `memory.log` | Page faults, frame allocation, swap-out, disk loads (Phase 2 grading focus) |
| `scheduler.perf` | Summary performance metrics (written when the RR run exits cleanly) |

Two-CPU mode may use additional logs (e.g. per-CPU scheduler logs) depending on `TwoCPU.c` configuration.

---

## Scheduler arguments (reference)

The generator starts the scheduler as:

`./scheduler.out <algorithm> <quantum> <N> <M> <clearance_quantum>`

- **argv[1]**: `1` = HPF, `2` = RR, `3` = Two-CPU  
- **argv[2]**: RR quantum (also passed for other modes but only meaningful for RR)  
- **argv[3]**, **argv[4]**: Two-CPU steal parameters **N**, **M**  
- **argv[5]**: RR **K** (clearance quantum for NRU **R** reset)

---

## IPC keys (developer note)

Shared keys are defined in `headers.h` (e.g. `MQKEY`, `SHKEY`, `MEMREQ_MQ_KEY`). If a previous run crashed, stale message queues or shared memory segments can block a new run; on Linux you can inspect/remove them with `ipcs` / `ipcrm` as appropriate.
