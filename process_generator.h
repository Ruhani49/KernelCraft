#include "headers.h"
#define INPUT_FILE "processes.txt"

static int scheduler_queue_id;   // Global variable to hold the message queue ID for the scheduler (necessary for resource cleanup)
static int scheduler_process_id; // Global variable to hold the scheduler process ID (necessary for cleanup)

/// @brief Struct to hold the scheduling algorithm choice and its parameters
struct scheduler_params
{
    char algorithm[8];                 // 1 for HPF, 2 for RR, 3 for FCFS
    char quantum[8];                   // Only for RR
    char clearance_quantum[8];         // Only for RR
    char steal_cycles[8];              // Only for FCFS
    char load_difference_threshold[8]; // Only for FCFS
};


void clearResources(int);

/// @brief Destroys the clock and any IPC resources used by the process generator
/// @param terminateAll If true, also terminates the scheduler and any other processes using the clock
void cleanUp(int terminateAll);

/// @brief Reads the input file and fills the processes array with the process information
/// @param filename The name of the input file
/// @param processes The array of process structs to fill
void read_file(char *filename, struct process *processes);

/// @brief Counts the number of non-comment lines in `filename` to determine the number of processes
/// @param filename The name of the input file
/// @return The number of processes in the input file
int get_process_count(char *filename);

/// @brief Gets the scheduling algorithm choice and its parameters from the user and fills the `params` struct
/// @param params The scheduling algorithm choice and its parameters
void get_user_input(struct scheduler_params *params);

/// @brief Creates the clock process
void create_clock();

/// @brief Creates the scheduler process and passes the parameters to it
/// @param params The scheduling algorithm choice and its parameters
void create_scheduler(struct scheduler_params *params);

/// @brief Creates a message queue for the scheduler to receive process information upon process arrival
/// @return The ID of the created message queue
int create_scheduler_queue();

/// @brief Dispatches processes to the scheduler based on their arrival times
/// @param processes The array of processes to dispatch
/// @param process_count The number of processes in the array
/// @param scheduler_queue The ID of the scheduler message queue
void dispatch_processes(struct process *processes, int process_count, int scheduler_queue);
