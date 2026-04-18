#ifndef SCHED_H
#define SCHED_H
#include "headers.h"
#include "queue.h"
#include "hash_table.h"
#define LOG_FILE "scheduler.log"
#define HASH_TABLE_SIZE 10
// process state
#define WAITING 0
#define RUNNING 1

// log state
#define STARTED 0
#define RESUMED 1
#define STOPPED 2
#define FINISHED 3
#define STOLEN 4


#define SWITCH_OVERHEAD 1
#define STEAL_OVERHEAD 3

// Global variables for the scheduler

// Scheuler variables
extern bool generator_done;
extern Queue cpu_queue;
extern PCB *currentProcess;
extern int msgq_id;
extern HashTable pcb_table;
extern int remainingTime;


// Round robin: signal handler and RR() share this state
extern bool rr_active;
extern int rr_quantum_remaining;
extern int rr_switch_overhead;


typedef struct PCB
{
    int id;
    int pid;
    int arrival;
    int runTime;
    int startTime;
    int remainingTime;
    int waitTime;
    int priority;
    int state;
} PCB;


typedef struct {
    int total_processes;
    int total_useful_time;
    int total_waiting_time;
    float total_wta;
    float *wtas;            // Dynamic array to store WTAs for Std Dev calculation
    int wtas_capacity;
} PerfMetrics;

// Global metrics for 1-CPU architectures (HPF, RR)
extern PerfMetrics global_metrics;

/// @brief Dequeues a process from the ready queue and starts/resumes it, depending on whether it has been started before. If `overhead` is true, also accounts for context switch overhead time.
/// @param overhead Specifies whether to account for context switch overhead time when starting/resuming the process.
void dequeuePCB(Queue *queue, PCB** currentProcess);

/// @brief Creates a process control block and adds it to the ready queue.
/// @param message The message containing the process information.
/// @param byPriority Flag indicating whether to enqueue by priority (for HPF) or just enqueue at the back. (for RR and FCFS)
/// @return A pointer to the created PCB, or NULL if memory allocation failed.
PCB* enqueuePCB(Queue *queue, struct schedMsgbuff message, bool byPriority);


/// @brief Executes the process represented by `block`, starting it if it hasn't been started before or resuming it if it has been preempted.
/// @param block The process control block representing the process to execute.
void executeProcess(PCB *block);


/// @brief Utility function to get the state as a string for logging purposes.
/// @param state The state to convert to a string.
/// @return string representation of the state.
const char *stateToString(int state);


/// @brief Logs the state of a process to the log file.
/// @param pcb The process control block representing the process to log.
/// @param logState The state to log.
/// @param TA The turn-around time.
/// @param WTA The weighted turn-around time.
void logProcess(const PCB *pcb, int logState, int TA, float WTA);


/// @brief Handler for the SIGCHLD signal sent by the process itself upon termination. Logs the process's finish event and updates its state accordingly.
void processFinished();


/// @brief Handler for the SIGUSR2 signal sent by the process generator to indicate that no more processes will be arriving. Sets a flag.
void endInput();


/// @brief Scheduling algorithm: Highest-Priority-First.
void HPF();

/// @brief Scheduling algorithm: Round Robin.
/// @param quantum The time quantum to use for Round Robin scheduling. Must be greater than 0.
void RR(int quantum);

/// @brief Scheduling algorithm: Two-CPU First-Come-First-Serve.
void TwoCPU(int N, int M);


/// @brief Interrupt handler for SIGINT to clean up resources and terminate the scheduler gracefully.
void interruptHandler();

/// @brief Cleans up resources used by the scheduler and any IPC resources.
void cleanUp();

/// @brief Creates a semaphore for synchronizing access to shared resources between the scheduler and the processes.
/// @param semid Semaphore ID to store the created semaphore's ID.
/// @return Status of the semaphore creation. (0 for success, -1 for failure)
int create_semaphore(int *semid);


/// @brief Creates a message queue to be used for the two-cpu main scheduler, dispatch processes to the two CPUs.
/// @param key The key to use for creating the message queue.
/// @return The ID of the created message queue
int create_process_queue(int key);

/// @brief Updates the waiting time of a process (PCB) based on the current clock time, its arrival time, its total run time, and its remaining time.
/// @param pcb The process control block representing the process to update the waiting time for.
void sync_pcb_wait(PCB *pcb);


/// @brief Utility function to wait until the next clock tick.
void wait_next_clock_tick();


/**
 * @brief Initializes the performance metrics structure.
 */
void initPerfMetrics(PerfMetrics *metrics);

/**
 * @brief Adds a finished process's stats to the metrics tracker.
 */
void addProcessMetrics(PerfMetrics *metrics, int runTime, int waitTime, float wta);

/**
 * @brief Computes final metrics and writes them to the specified .perf file.
 */
void generatePerfFile(const char *filename, const PerfMetrics *metrics, int total_elapsed_time);

/**
 * @brief Frees the dynamically allocated arrays inside the metrics structure.
 */
void freePerfMetrics(PerfMetrics *metrics);


#endif