#include "process_generator.h"

int main(int argc, char *argv[])
{
    signal(SIGINT, clearResources);

    // 1. Read the input files.
    char input_filename[256];
    snprintf(input_filename, sizeof(input_filename), "%s", INPUT_FILE);
    // printf("Enter the name of the input file: ");
    // scanf("%s", input_filename);
    
    int process_count = get_process_count(input_filename);
    struct process processes[process_count];
    read_file(input_filename, processes);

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

static bool is_ignorable_line(const char *line)
{
    if (!line)
        return true;

    while (*line == ' ' || *line == '\t' || *line == '\r' || *line == '\n')
        line++;

    return (*line == '\0' || *line == '#');
}

void read_file(char *filename, struct process *processes)
{
    FILE *f;
    f = fopen(filename, "r");
    char line[1024];
    int i = 0;
    while (fgets(line, sizeof(line), f) != NULL)
    {
        if (is_ignorable_line(line))
            continue;

        if (sscanf(line, "%d %d %d %d %d %d", &processes[i].id, &processes[i].arrival_time, &processes[i].run_time, &processes[i].priority, &processes[i].base, &processes[i].limit) == 6)
        {
            i++;
        }
    }
    fclose(f);
}

void get_user_input(struct scheduler_params *params)
{
    params->algorithm[0] = '\0';
    params->quantum[0] = '\0';
    params->clearance_quantum[0] = '\0';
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
        printf("Enter the clearance quantum time: ");
        scanf("%s", params->clearance_quantum);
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
        execl("./scheduler.out", "./scheduler.out", params->algorithm, params->quantum, params->steal_cycles, params->load_difference_threshold, params->clearance_quantum, NULL);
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
    int dispatched_count = 0;
    int i = 0;
    int last_signaled_time = -1;
    while (dispatched_count < process_count)
    {
        int current_time = getClk();
        if (current_time != last_signaled_time)
        {
            while (i < process_count && processes[i].arrival_time <= current_time)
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
            kill(scheduler_process_id, SIGUSR1);
            last_signaled_time = current_time;
        }
    }
}