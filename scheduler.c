#include "headers.h"
#include "queue.h"

// process state
#define WAITING 0
#define RUNNING 1
#define FINISHED 2

// log state
#define STARTED 0
#define RESUMED 1
#define STOPPED 2
#define FINNISHED 3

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

struct msgbuff
{
    long mtype;
    int client_id;
    struct process process;
};

void createProcess(struct msgbuff message);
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

void createProcess(struct msgbuff message)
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
    if (kill(pid, SIGSTOP) == -1)
    {
        perror("kill SIGSTOP");
    }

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
    case FINNISHED:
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

    if (logState == FINNISHED)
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
    Log(currentProcess, FINNISHED, TA, WTA);
    int status;
    waitpid(currentProcess->pid, &status, 0);
    free(currentProcess);
    currentProcess = NULL;
}

void endInput(int signum)
{
    generator_done = true;
}

void FCFS()
{
    // TODO
    initClk();
    initializeQueue(&ready);
    struct msgbuff message;
    int rec_val;
    struct msqid_ds buf;
    while (1)
    {
        if (msgctl(msgq_id, IPC_STAT, &buf) == -1)
        {
            perror("msgctl failed");
            break;
        }

        rec_val = msgrcv(msgq_id, &message, sizeof(message.process), 1, IPC_NOWAIT | MSG_NOERROR);
        if (rec_val != -1)
        {
            createProcess(message);
        }
        if (!currentProcess)
        {
            int currentTime = getClk();
            while (currentTime == getClk())
            {
            };
            currentProcess = peek(&ready);
            if (currentProcess)
            {
                if (currentProcess->startTime == -1)
                {
                    currentProcess->startTime = getClk();
                    Log(currentProcess, STARTED, 0, 0);
                }
                else
                    Log(currentProcess, RESUMED, 0, 0);
                dequeue(&ready);
                currentProcess->state = RUNNING;
                kill(currentProcess->pid, SIGCONT);
            }
        }

        if (generator_done && buf.msg_qnum == 0 && isEmpty(&ready) && !currentProcess)
        {
            break;
        }
    }
}

void HPF()
{
    // TODO
}

void RR()
{
    // TODO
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