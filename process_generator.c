#include "headers.h"
#define INPUT_FILE "processes.txt"

static int scheduler_queue_id;   // Global variable to hold the message queue ID for the scheduler (necessary for resource cleanup)
static int scheduler_process_id; // Global variable to hold the scheduler process ID (necessary for cleanup)

/// @brief Struct to hold the scheduling algorithm choice and its parameters
struct scheduler_params
{
    char algorithm[8];                 // 1 for HPF, 2 for RR, 3 for FCFS
    char quantum[8];                   // Only for RR
    char steal_cycles[8];              // Only for FCFS
    char load_difference_threshold[8]; // Only for FCFS
};

/// @brief Struct for messages sent to the scheduler, containing the process information
struct schedMsgbuff
{
    long mtype;
    struct process mprocess;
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

int main(int argc, char *argv[])
{
    signal(SIGINT, clearResources);

    // 1. Read the input files.
    int process_count = get_process_count(INPUT_FILE);
    struct process processes[process_count];
    read_file(INPUT_FILE, processes);

    // 2. Ask the user for the chosen scheduling algorithm and its parameters, if there are any.
    struct scheduler_params params;
    get_user_input(&params);

    // 3. Initiate and create the scheduler and clock processes.
    create_clock();
    scheduler_queue_id = create_scheduler_queue();
    create_scheduler(&params);

    // 4. Use this function after creating the clock process to initialize clock
    initClk();

    // 5. Create a data structure for processes and provide it with its parameters.
    // Done

    // 6. Send the information to the scheduler at the appropriate time.
    dispatch_processes(processes, process_count, scheduler_queue_id);

    // 7. Clear clock resources

    cleanUp(0);
    wait(NULL); // Wait for the scheduler to finish before exiting
}

void clearResources(int signum)
{
    msgctl(scheduler_queue_id, IPC_RMID, NULL);
    destroyClk(true);
    printf("[process_generator.c]: Process Generator terminating!\n");
    exit(0);
}

void cleanUp(int terminateAll)
{
    printf("[process_generator.c]: Cleaning up resources...\n");

    printf("[process_generator.c]: Checking if all messages are processed...\n");
    struct msqid_ds buf;
    do
    {
        msgctl(scheduler_queue_id, IPC_STAT, &buf);
    } while (buf.msg_qnum > 0);

    if (!terminateAll)
    {
        printf("[process_generator.c]: Signaling death of generator...\n");
        kill(scheduler_process_id, SIGUSR2);
    }
    printf("[process_generator.c]: Deleting message queue...\n");
    msgctl(scheduler_queue_id, IPC_RMID, NULL);
    if (terminateAll)
    {
        printf("[process_generator.c]: Nuking all processes...\n");
    }
    else
    {
        printf("[process_generator.c]: Only terminating generator...\n");
    }

    destroyClk(terminateAll);
}

int get_process_count(char *filename)
{
    FILE *f = fopen(filename, "r");
    char line[1024];
    int process_count = 0;
    while (fgets(line, sizeof(line), f) != NULL)
    {
        if (line[0] != '#')
        {
            process_count++;
        }
    }
    rewind(f);
    fclose(f);
    return process_count;
}

void read_file(char *filename, struct process *processes)
{
    FILE *f;
    f = fopen(filename, "r");
    char line[1024];
    int i = 0;
    while (fgets(line, sizeof(line), f) != NULL)
    {
        if (line[0] == '#')
            continue;

        sscanf(line, "%d %d %d %d", &processes[i].id, &processes[i].arrival_time, &processes[i].run_time, &processes[i].priority);
        i++;
    }
    fclose(f);
}

void get_user_input(struct scheduler_params *params)
{
    params->algorithm[0] = '\0';
    params->quantum[0] = '\0';
    params->steal_cycles[0] = '\0';
    params->load_difference_threshold[0] = '\0';

    do
    {
        printf("Choose a scheduling algorithm:\n");
        printf("1. HPF\n");
        printf("2. RR\n");
        printf("3. FCFS (2-CPU)\n");
        scanf("%s", params->algorithm);
    } while (strcmp(params->algorithm, "2") != 0 && strcmp(params->algorithm, "1") != 0 && strcmp(params->algorithm, "3") != 0);

    if (strcmp(params->algorithm, "2") == 0)
    {
        printf("Enter the quantum time: ");
        scanf("%s", params->quantum);
    }

    if (strcmp(params->algorithm, "3") == 0)
    {
        printf("Enter N (The number of cycles between steals): ");
        scanf("%s", params->steal_cycles);
        printf("Enter M (The load difference threshold): ");
        scanf("%s", params->load_difference_threshold);
    }
}

void create_clock()
{
    pid_t pid = fork();
    if (pid == 0)
    {
        execl("./clk.out", "./clk.out", NULL);
        perror("execl failed");
        exit(1);
    }
    else if (pid < 0)
    {
        perror("fork failed");
        exit(1);
    }
}

void create_scheduler(struct scheduler_params *params)
{
    pid_t pid = fork();
    if (pid == 0)
    {
        execl("./scheduler.out", "./scheduler.out", params->algorithm, params->quantum, params->steal_cycles, params->load_difference_threshold, NULL);
        perror("execl failed");
        msgctl(scheduler_queue_id, IPC_RMID, NULL);
        destroyClk(true);
        exit(1);
    }
    else if (pid < 0)
    {
        perror("fork failed");
        msgctl(scheduler_queue_id, IPC_RMID, NULL);
        destroyClk(true);
        exit(1);
    }
    else
    {
        scheduler_process_id = pid;
    }
}

int create_scheduler_queue()
{
    int msgid = msgget(MQKEY, 0666 | IPC_CREAT);
    if (msgid == -1)
    {
        perror("msgget failed");
        destroyClk(true);
        exit(1);
    }
    return msgid;
}

void dispatch_processes(struct process *processes, int process_count, int scheduler_queue_id)
{
    int current_time = 0;
    int dispatched_count = 0;
    int i = 0;
    while (dispatched_count < process_count)
    {
        current_time = getClk();
        if (processes[i].arrival_time <= current_time)
        {
            struct schedMsgbuff message;
            message.mtype = 1;
            message.mprocess = processes[i];
            if (msgsnd(scheduler_queue_id, &message, sizeof(message) - sizeof(long), 0) == -1)
            {
                perror("msgsnd failed");
                cleanUp(1);
                exit(1);
            }

            printf("[process_generator.c]: Dispatched process %d at time %d\n", processes[i].id, current_time);
            dispatched_count++;
            i++;
        }
    }
}