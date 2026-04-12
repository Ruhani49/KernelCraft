#include "headers.h"
#include "queue.h"

#define LOG_FILE "scheduler.log"

// process state
#define WAITING 0
#define RUNNING 1

// log state
#define STARTED 0
#define RESUMED 1
#define STOPPED 2
#define FINISHED 3

Queue ready;

bool generator_done = false;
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

// i have removed the client_id from the msgbuff struct to match the process_generator's schedMsgbuff
struct msgbuff
{
    long mtype;
    struct process process;
};
void dequeueProcess(bool overhead);
void enqueuePCB(struct msgbuff message);
void createProcess(PCB *block);
const char *stateToString(int state);
void Log(const PCB *pcb, int logState, int TA, float WTA);
void processFinished(int signum);
void endInput(int signum);
void FCFS();
void HPF();
void RR();
void TwoCPU();
int get_remaining_time();
void interruptHandler(int signum);
void cleanUp();
int create_semaphore(int *semid);

/// @brief Creates a shared memory segment to store the remaining time of the currently running process, allowing the scheduler to preempt it and update the remaining time as needed
/// @return The ID of the created shared memory segment
int *create_shared_rem_time();
PCB *currentProcess = NULL;
int msgq_id;
int *remainingTime;
int semid;
static int RR_quantum = 1;

// Round robin: signal handler and RR() share this state
static bool rr_active = false;
static int rr_quantum_remaining = 0;
static int rr_switch_overhead = 0;

// helper function that updates the waiting time of a process (PCB)
static void sync_pcb_wait(PCB *pcb)
{
    if (!pcb)
        return;
    pcb->waitTime = getClk() - pcb->arrival - (pcb->runTime - pcb->remainingTime);
    if (pcb->waitTime < 0)
        pcb->waitTime = 0;
}

static void wait_next_clock_tick()
{
    int t = getClk();
    while (getClk() == t)
        ;
}

int main(int argc, char *argv[])
{

    signal(SIGUSR1, processFinished);
    signal(SIGUSR2, endInput);
    signal(SIGINT, interruptHandler);
    FILE *log = fopen(LOG_FILE, "w");
    if (log)
    {
        fprintf(log, "#At time x process y state arr w total z remain y wait k\n");
        fclose(log);
    }
    if (argc > 1)
    {
        if (create_semaphore(&semid) == -1)
        {
            cleanUp();
            exit(3);
        }
        remainingTime = create_shared_rem_time();

        int status = get_scheduler_queue(&msgq_id);
        if (status == -1)
        {
            cleanUp();
            exit(2);
        }
        char *algorithm = argv[1];
        if (!strcmp(algorithm, "1"))
        {
            HPF();
        }
        else if (!strcmp(algorithm, "2"))
        {
            if (argc > 2 && argv[2] != NULL)
                RR_quantum = atoi(argv[2]);
            else
                RR_quantum = 1;

            if (RR_quantum < 1)
                RR_quantum = 1;
            RR();
        }
        else if (!strcmp(algorithm, "3"))
        {
            FCFS();
            // TwoCPU();
        }
        else
        {
            printf("Invalid algorithm\n");
        }
        // TODO implement the scheduler :)
        // upon termination release the clock resources.
    }
    else
    {
        printf("invalid input\n");
    }
    cleanUp();
    destroyClk(true);
}

void createProcess(PCB *block)
{

    int pid = fork();
    if (pid == -1)
    {
        perror("fork");
        free(block);
        return;
    }

    if (pid == 0)
    {
        char remainingTime[16];
        snprintf(remainingTime, sizeof(remainingTime), "%d", block->remainingTime);
        execl("./process.out", "./process.out", remainingTime, (char *)NULL);
        perror("execl process.out");
        exit(1);
    }
    block->pid = pid;
}

void dequeueProcess(bool overhead)
{
    currentProcess = peek(&ready);
    if (currentProcess)
    {
        if (overhead)
        {
            wait_next_clock_tick();
        }
        if (currentProcess->startTime == -1)
        {
            currentProcess->startTime = getClk();
            sync_pcb_wait(currentProcess);
            createProcess(currentProcess);
            Log(currentProcess, STARTED, 0, 0);
            printf("[scheduler.c]: Process %d started at time %d\n", currentProcess->id, getClk());
        }
        else
        {
            sync_pcb_wait(currentProcess);
            kill(currentProcess->pid, SIGCONT);
            Log(currentProcess, RESUMED, 0, 0);
            printf("[scheduler.c]: Process %d resumed at time %d with remaining time %d\n", currentProcess->id, getClk(), currentProcess->remainingTime);
        }

        dequeue(&ready);
        currentProcess->state = RUNNING;
    }
}

void enqueuePCB(struct msgbuff message)
{
    struct process process = message.process;
    PCB *block = (PCB *)malloc(sizeof(PCB));

    if (!block)
    {
        perror("malloc PCB");
        return;
    }

    block->startTime = -1;
    block->remainingTime = process.run_time;
    block->runTime = process.run_time;
    block->waitTime = 0;
    block->state = WAITING;
    block->arrival = process.arrival_time;
    block->id = process.id;
    block->priority = process.priority;
    block->pid = -1;

    enqueue(&ready, block);
}

void enqueuePCBHPF(struct msgbuff message)
{
    struct process process = message.process;
    PCB *block = (PCB *)malloc(sizeof(PCB));

    if (!block)
    {
        perror("malloc PCB");
        return;
    }

    block->startTime = -1;
    block->remainingTime = process.run_time;
    block->runTime = process.run_time;
    block->waitTime = 0;
    block->state = WAITING;
    block->arrival = process.arrival_time;
    block->id = process.id;
    block->priority = process.priority;
    block->pid = -1;

    enqueueByPriority(&ready, block, process.priority);
}

const char *stateToString(int state)
{
    switch (state)
    {
    case STARTED:
        return "started";
    case RESUMED:
        return "resumed";
    case STOPPED:
        return "stopped";
    case FINISHED:
        return "finished";
    default:
        return "unknown";
    }
}

void Log(const PCB *pcb, int logState, int TA, float WTA)
{
    if (!pcb)
    {
        return;
    }

    FILE *myFile = fopen(LOG_FILE, "a");
    if (!myFile)
    {
        perror("fopen scheduler.log");
        return;
    }

    fprintf(myFile,
            "At time %d process %d state %s arr %d total %d remain %d wait %d",
            getClk(), pcb->id, stateToString(logState), pcb->arrival,
            pcb->runTime, pcb->remainingTime, pcb->waitTime);

    if (logState == FINISHED)
    {
        fprintf(myFile, " TA %d WTA %.2f", TA, WTA);
    }

    fprintf(myFile, "\n");
    fclose(myFile);
}

void processFinished(int signum)
{
    printf("[scheduler.c]: Received SIGUSR1, process %d finished at time %d\n", currentProcess ? currentProcess->id : -1, getClk());
    int finishTime = getClk();
    if (!currentProcess)
        return;
    currentProcess->remainingTime = 0;
    sync_pcb_wait(currentProcess);
    int TA = finishTime - currentProcess->arrival;
    float WTA = (float)TA / currentProcess->runTime;
    currentProcess->state = FINISHED;
    Log(currentProcess, FINISHED, TA, WTA);
    int status;
    // Reap the finished child process to prevent zombies
    waitpid(currentProcess->pid, &status, 0);
    printf("[scheduler.c]: Process %d finished at time %d\n", currentProcess->id, finishTime);
    free(currentProcess);
    currentProcess = NULL;
    if (rr_active)
    {
        rr_quantum_remaining = 0;
        rr_switch_overhead = 1;
        return;
    }
    dequeueProcess(true);
}

void endInput(int signum)
{
    generator_done = true;
}

void FCFS()
{
    initClk();
    initializeQueue(&ready);
    struct msgbuff message;
    struct msqid_ds buf;
    while (1)
    {
        if (generator_done && isEmpty(&ready) && !currentProcess)
        {
            printf("All processes finished, exiting...\n");
            break;
        }
        else if (generator_done)
        {
            printf("Generator done, waiting for remaining processes to finish...\n");
            pause();
            continue;
        }
        // converted to while loop to handle multiple messages
        while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.process), 1, !IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("Received process %d at time %d\n", message.process.id, getClk());
            enqueuePCB(message);
            if (!currentProcess)
            {
                dequeueProcess(false);
            }
        }
    }
}

void HPF()
{
    initClk();
    initializeQueue(&ready);
    struct msgbuff message;
    struct msqid_ds buf;
    // BUG if a process is finished when another process arrives with higher priority than the currently running process. Then the finished process will not have the chance to notify the scheduler of its completion and will be pre-empted with remaining time 0.
    while (1)
    {
        if (generator_done && isEmpty(&ready) && !currentProcess)
        {
            printf("[scheduler.c]: All processes finished, exiting...\n");
            break;
        }
        else if (generator_done)
        {
            printf("[scheduler.c]: Generator done, waiting for remaining processes to finish...\n");
            pause();
            continue;
        }

        while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.process), 1, !IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("[scheduler.c]: Received process %d at time %d\n", message.process.id, getClk());
            enqueuePCBHPF(message);
            if (!currentProcess)
            {
                dequeueProcess(false);
            }
            else
            {
                PCB *next = peek(&ready);
                if (next && next->priority < currentProcess->priority)
                {
                    // Preempt the current process and log the preemption event
                    kill(currentProcess->pid, SIGINT);
                    currentProcess->state = WAITING;
                    currentProcess->remainingTime = get_remaining_time();
                    sync_pcb_wait(currentProcess);
                    Log(currentProcess, STOPPED, 0, 0);
                    printf("[scheduler.c]: Process %d preempted at time %d\n", currentProcess->id, getClk());
                    // Re-enqueue the preempted process with its original priority
                    enqueueByPriority(&ready, currentProcess, currentProcess->priority);
                    // Dequeue the next process to run
                    dequeueProcess(true);
                }
            }
        }
    }
}

void RR()
{
    rr_active = true;
    rr_quantum_remaining = 0;
    rr_switch_overhead = 0;
    int logged_end_of_generator = false;
    int last_decrement_time = 1;
    initClk();
    initializeQueue(&ready);

    struct msgbuff message;

    while (1)
    {

        // Gets number of remaining messages from generator
        while (msgrcv(msgq_id, &message, sizeof(message.process), 1, IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("[scheduler.c]: Received process %d at time %d\n", message.process.id, getClk());
            enqueuePCB(message);
        }

        if (generator_done && isEmpty(&ready) && !currentProcess && rr_switch_overhead == 0)
        {
            printf("[scheduler.c]: All processes finished, exiting...\n");
            break;
        }
        else if (generator_done && !logged_end_of_generator)
        {
            printf("[scheduler.c]: Generator done, waiting for remaining processes to finish...\n");
            logged_end_of_generator = true;
        }

        // context switch overhead between processes
        if (rr_switch_overhead > 0)
        {
            if (getClk() - last_decrement_time >= 1)
            {
                printf("[scheduler.c]: Context switch overhead at time %d\n", getClk());
                last_decrement_time = getClk();
                rr_switch_overhead--;
            }
            continue;
        }

        if (currentProcess && getClk() - last_decrement_time >= 1)
        {
            last_decrement_time = getClk();
            printf("[scheduler.c]: Decrementing time quantum for process %d\n", currentProcess->id);
            rr_quantum_remaining--;
            if (currentProcess->remainingTime > 0)
            {
                currentProcess->remainingTime--;
            }

            if (currentProcess->remainingTime <= 0)
            {
                // Continue to let process signal its completion and be reaped in processFinished handler
                continue;
            }
            if (rr_quantum_remaining <= 0)
            {
                if (!isEmpty(&ready))
                {
                    printf("[scheduler.c]: Time quantum expired for process %d\n", currentProcess->id);
                    kill(currentProcess->pid, SIGINT);
                    currentProcess->remainingTime = get_remaining_time();
                    sync_pcb_wait(currentProcess);
                    Log(currentProcess, STOPPED, 0, 0);
                    enqueue(&ready, currentProcess);
                    currentProcess = NULL;
                    rr_switch_overhead = 1;
                    rr_quantum_remaining = 0;
                    continue;
                }else{
                    // No other process is waiting, just reset the quantum
                    rr_quantum_remaining = RR_quantum;
                    continue;
                }
            }
        }

        if (!currentProcess && !isEmpty(&ready))
        {
            PCB *next = dequeueFront(&ready);
            currentProcess = next;
            *remainingTime = currentProcess->remainingTime;
            rr_quantum_remaining = RR_quantum;
            sync_pcb_wait(currentProcess);
            // First time to start
            if (currentProcess->startTime == -1)
            {
                currentProcess->startTime = getClk();
                createProcess(currentProcess);
                if (currentProcess->pid > 0)
                {
                    Log(currentProcess, STARTED, 0, 0);
                }
                else
                {
                    perror("fork failed");
                }
            }
            else
            {
                Log(currentProcess, RESUMED, 0, 0);
                if (kill(currentProcess->pid, SIGCONT) == -1)
                {
                    perror("kill SIGCONT");
                }
            }
            currentProcess->state = RUNNING;
        }
    }
    rr_active = false;
}

void TwoCPU()
{
    // TODO
}

int *create_shared_rem_time()
{
    int shmid = shmget(SHRTKEY, 4, 0666 | IPC_CREAT);
    if (shmid == -1)
    {
        perror("shmget failed");
        cleanUp();
        exit(1);
    }
    int *rem_time = (int *)shmat(shmid, (void *)0, 0);
    if (rem_time == (void *)-1)
    {
        perror("shmat failed");
        cleanUp();
        exit(1);
    }
    return rem_time;
}

void cleanUp()
{
    printf("[scheduler.c]: Cleaning up scheduler resources...\n");
    if (currentProcess)
    {
        kill(currentProcess->pid, SIGKILL);
        free(currentProcess);
    }
    while (!isEmpty(&ready))
    {
        PCB *pcb = dequeueFront(&ready);
        if (pcb->pid > 0)
        {
            kill(pcb->pid, SIGKILL);
        }
        free(pcb);
    }
    int shm_id;
    get_shared_rem_time(&shm_id);
    shmctl(shm_id, IPC_RMID, (struct shmid_ds *)0);
    semctl(semid, 0, IPC_RMID);
}

int get_remaining_time()
{
    down(semid, 0);
    return *remainingTime;
}

/// @brief Creates a semaphore with the specified initial value
/// @param semid Semaphore id
/// @return Status of the semaphore creation (0 for success, -1 for failure)
int create_semaphore(int *semid)
{
    *semid = semget(SEMKEY, 1, 0666 | IPC_CREAT);
    if (*semid == -1)
    {
        perror("Error in create sem");
        return -1;
    }
    union Semun semun;
    semun.val = 0;
    if (semctl(*semid, 0, SETVAL, semun) == -1)
    {
        perror("Error in create_semaphore()");
        return -1;
    }
    return 0;
}

void interruptHandler(int signum)
{
    cleanUp();
    exit(0);
}