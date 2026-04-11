#include "headers.h"
#include "queue.h"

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
            FCFS();
        }
        else if (!strcmp(algorithm, "1"))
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
            TwoCPU();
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
            currentProcess->waitTime = getClk() - currentProcess->arrival;
            createProcess(currentProcess);
            Log(currentProcess, STARTED, 0, 0);
        }
        else
        {
            Log(currentProcess, RESUMED, 0, 0);
            currentProcess->waitTime = getClk() - currentProcess->arrival - (currentProcess->runTime - currentProcess->remainingTime);
            kill(currentProcess->pid, SIGCONT);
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

    FILE *myFile = fopen("scheduler.log", "a");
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
    int finishTime = getClk();
    if (!currentProcess)
        return;
    currentProcess->waitTime = finishTime - currentProcess->arrival - currentProcess->runTime;
    int TA = finishTime - currentProcess->arrival;
    float WTA = (float)TA / currentProcess->runTime;
    currentProcess->state = FINISHED;
    currentProcess->remainingTime = 0;
    Log(currentProcess, FINISHED, TA, WTA);
    int status;
    waitpid(currentProcess->pid, &status, 0);
    printf("Process %d finished at time %d\n", currentProcess->id, finishTime);
    free(currentProcess);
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
    int rec_val;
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
        rec_val = msgrcv(msgq_id, &message, sizeof(message.process), 1, !IPC_NOWAIT | MSG_NOERROR);
        if (rec_val != -1)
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
    // TODO
}

void RR()
{
    //     initClk();
    //     initializeQueue(&ready);

    //     FILE *log = fopen("scheduler.log", "w");
    //     if (log)
    //     {
    //         fprintf(log, "#At time x process y state arr w total z remain y wait k\n");
    //         fclose(log);
    //     }

    //     struct msgbuff message;
    //     struct msqid_ds buf;

    //     sigset_t mask, oldmask;
    //     sigemptyset(&mask);
    //     sigaddset(&mask, SIGUSR1);

    //     int switch_overhead_remaining = 0;
    //     int quantum_remaining = 0;
    //     int last_running_id = -1;
    //     int from_quantum_preempt = 0; // if from_quantum_preempt = 1 then the process was stopped because its quantum finished
    //     int rec_val;

    //     while (1)
    //     {
    //         wait_next_clock_tick();

    //         if (msgctl(msgq_id, IPC_STAT, &buf) == -1)
    //         {
    //             perror("msgctl failed");
    //             break;
    //         }
    //         sigprocmask(SIG_BLOCK, &mask, &oldmask);
    //         rec_val = msgrcv(msgq_id, &message, sizeof(message.process), 1, IPC_NOWAIT | MSG_NOERROR);
    //         while (rec_val != -1)
    //         {
    //             // createProcess(message);
    //         }
    //         if (generator_done && buf.msg_qnum == 0 && isEmpty(&ready) && !currentProcess && switch_overhead_remaining == 0)
    //         {
    //             sigprocmask(SIG_SETMASK, &oldmask, NULL);
    //             break;
    //         }
    //         if (!currentProcess && last_running_id != -1 && !isEmpty(&ready) && !from_quantum_preempt)
    //         {
    //             switch_overhead_remaining = 1;
    //             last_running_id = -1;
    //         }
    //         from_quantum_preempt = 0;
    //         if (switch_overhead_remaining > 0)
    //         {
    //             switch_overhead_remaining--;
    //             sigprocmask(SIG_SETMASK, &oldmask, NULL);
    //             continue;
    //         }

    //         if (currentProcess)
    //         {
    //             currentProcess->remainingTime = *remainingTime;

    //             if (currentProcess->remainingTime <= 0)
    //             {
    //                 last_running_id = currentProcess->id;
    //                 sigprocmask(SIG_SETMASK, &oldmask, NULL);
    //                 continue;
    //             }
    //             quantum_remaining--;
    //             if (quantum_remaining <= 0)
    //             {
    //                 sync_pcb_wait(currentProcess);
    //                 Log(currentProcess, STOPPED, 0, 0);
    //                 if (kill(currentProcess->pid, SIGSTOP) == -1)
    //                 {
    //                     perror("kill SIGSTOP");
    //                 }
    //                 enqueueBack(&ready, currentProcess);
    //                 currentProcess = NULL;
    //                 switch_overhead_remaining = 1;
    //                 from_quantum_preempt = 1;
    //                 last_running_id = -1;
    //                 sigprocmask(SIG_SETMASK, &oldmask, NULL);
    //                 continue;
    //             }
    //         }

    //         if (!currentProcess && !isEmpty(&ready))
    //         {
    //             PCB *next = dequeueFront(&ready);
    //             currentProcess = next;
    //             *remainingTime = currentProcess->remainingTime;
    //             quantum_remaining = RR_quantum;
    //             sync_pcb_wait(currentProcess);
    //             if (currentProcess->startTime == -1)
    //             {
    //                 currentProcess->startTime = getClk();
    //                 Log(currentProcess, STARTED, 0, 0);
    //             }
    //             else
    //             {
    //                 Log(currentProcess, RESUMED, 0, 0);
    //             }
    //             currentProcess->state = RUNNING;
    //             if (kill(currentProcess->pid, SIGCONT) == -1)
    //             {
    //                 perror("kill SIGCONT");
    //             }
    //         }
    //         if (currentProcess)
    //         {
    //             last_running_id = currentProcess->id;
    //         }
    //         else
    //         {
    //             last_running_id = -1;
    //         }
    //         sigprocmask(SIG_SETMASK, &oldmask, NULL);
    //     }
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
    printf("Cleaning up scheduler resources...\n");
    int shm_id;
    get_shared_rem_time(&shm_id);
    shmctl(shm_id, IPC_RMID, (struct shmid_ds *)0);
    semctl(semid, 0, IPC_RMID);
}

int get_remaining_time()
{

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