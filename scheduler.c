#include "scheduler.h"
#include "queue.h"

static bool generator_done = false;
static Queue cpu1_queue;
static Queue cpu2_queue;
static PCB *currentProcess = NULL;
static int msgq_id;
static int semid;

// TODO Add a pcb array to store processes.



// Round robin: signal handler and RR() share this state
static bool rr_active = false;
static int rr_quantum_remaining = 0;
static int rr_switch_overhead = 0;

// TwoCPU: signal handler and TwoCPU() share this state
static bool twocpu_active = false;
static int twocpu_switch_overhead = 0;

int main(int argc, char *argv[])
{

    signal(SIGCHLD, processFinished);
    signal(SIGUSR2, endInput);
    
    FILE *log = fopen(LOG_FILE, "w");
    if (log)
    {
        fprintf(log, "#At time x process y state arr w total z remain y wait k\n");
        fclose(log);
    }
    if (argc > 1)
    {

        int status = get_scheduler_queue(&msgq_id);
        if (status == -1)
        {
            exit(2);
        }
        
        char *algorithm = argv[1];
        if (!strcmp(algorithm, "1"))
        {
            HPF();
            
        }
        else if (!strcmp(algorithm, "2"))
        {
            int quantum_arg = 1;
            if (argc > 2 && argv[2] != NULL)
                quantum_arg = atoi(argv[2]);

            if (quantum_arg < 1)
                quantum_arg = 1;
            RR(quantum_arg);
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
    }
    else
    {
        printf("invalid input\n");
    }
    
    destroyClk(true);
}

void FCFS()
{
    initClk();
    initializeQueue(&cpu1_queue);
    if(create_semaphore(&semid) == -1)
    {
        perror("Error in create_semaphore");
        cleanUp();
        exit(1);
    }
    signal(SIGINT, interruptHandler);
    struct schedMsgbuff message;
    struct msqid_ds buf;
    while (1)
    {
        if (generator_done && isEmpty(&cpu1_queue) && !currentProcess)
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
        while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, !IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("Received process %d at time %d\n", message.mprocess.id, getClk());
            enqueuePCB(&cpu1_queue, message, 0);
            if (!currentProcess)
            {
                dequeuePCB(&cpu1_queue, false, currentProcess);
            }
        }
    }
}

void HPF()
{
    initClk();
    initializeQueue(&cpu1_queue);
    if(create_semaphore(&semid) == -1)
    {
        perror("Error in create_semaphore");
        cleanUp();
        exit(1);
    }
    signal(SIGINT, interruptHandler);
    struct schedMsgbuff message;
    struct msqid_ds buf;
    int most_recent_start_time = getClk();
    while (1)
    {
        if (generator_done && isEmpty(&cpu1_queue) && !currentProcess)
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

        while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, !IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("[scheduler.c]: Received process %d at time %d\n", message.mprocess.id, getClk());
            enqueuePCB(&cpu1_queue, message, 1);
            if (!currentProcess)
            {
                dequeuePCB(&cpu1_queue, false, currentProcess);
            }
            else
            {
                PCB *next = peek(&cpu1_queue);
                if (next && next->priority < currentProcess->priority)
                {
                    // Preempt the current process and log the preemption event
                    if (currentProcess->runTime - (getClk() - most_recent_start_time) <= 0)
                    {
                        continue;
                    }
                    kill(currentProcess->pid, SIGINT);
                    currentProcess->state = WAITING;
                    currentProcess->remainingTime = currentProcess->runTime - (getClk() - most_recent_start_time);
                    sync_pcb_wait(currentProcess);
                    logProcess(currentProcess, STOPPED, 0, 0);
                    printf("[scheduler.c]: Process %d preempted at time %d\n", currentProcess->id, getClk());
                    // Re-enqueue the preempted process with its original priority
                    enqueueByPriority(&cpu1_queue, currentProcess, currentProcess->priority);
                    // Dequeue the next process to run
                    most_recent_start_time = getClk();
                    dequeuePCB(&cpu1_queue, true, currentProcess);
                }
            }
        }
    }
    cleanUp();
}

void RR(int quantum)
{
    rr_active = true;
    rr_quantum_remaining = 0;
    rr_switch_overhead = 0;
    int logged_end_of_generator = false;
    int last_clock_update = 1;
    initClk();
    initializeQueue(&cpu1_queue);
    if(create_semaphore(&semid) == -1)
    {
        perror("Error in create_semaphore");
        cleanUp();
        exit(1);
    }
    signal(SIGINT, interruptHandler);

    struct schedMsgbuff message;

    while (1)
    {

        // Gets number of remaining messages from generator
        while (msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("[scheduler.c]: Received process %d at time %d\n", message.mprocess.id, getClk());
            enqueuePCB(&cpu1_queue, message, 0);
        }

        if (generator_done && isEmpty(&cpu1_queue) && !currentProcess && rr_switch_overhead == 0)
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
            if (getClk() - last_clock_update >= 1)
            {
                printf("[scheduler.c]: Context switch overhead at time %d\n", getClk());
                last_clock_update = getClk();
                rr_switch_overhead--;
            }
            continue;
        }

        if (currentProcess && getClk() - last_clock_update >= 1)
        {
            last_clock_update = getClk();
            printf("[scheduler.c]: Decrementing time quantum for process %d at time %d\n", currentProcess->id, getClk());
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
                if (!isEmpty(&cpu1_queue))
                {
                    printf("[scheduler.c]: Time quantum expired for process %d at time %d\n", currentProcess->id, getClk());
                    kill(currentProcess->pid, SIGINT);
                    sync_pcb_wait(currentProcess);
                    logProcess(currentProcess, STOPPED, 0, 0);
                    enqueue(&cpu1_queue, currentProcess);
                    currentProcess = NULL;
                    rr_switch_overhead = SWITCH_OVERHEAD;
                    rr_quantum_remaining = 0;
                }else{
                    // No other process is waiting, just reset the quantum
                    rr_quantum_remaining = quantum;
                }
            }
        }else if (!currentProcess && !isEmpty(&cpu1_queue))
        {
            PCB *next = dequeueFront(&cpu1_queue);
            currentProcess = next;
            rr_quantum_remaining = quantum;
            sync_pcb_wait(currentProcess);
            
            if (currentProcess->startTime == -1)
            {
                currentProcess->startTime = getClk();
                executeProcess(currentProcess);
                if (currentProcess->pid > 0)
                {
                    logProcess(currentProcess, STARTED, 0, 0);
                }
                else
                {
                    perror("fork failed");
                }
            }
            else
            {
                logProcess(currentProcess, RESUMED, 0, 0);
                if (kill(currentProcess->pid, SIGCONT) == -1)
                {
                    perror("kill SIGCONT");
                }
            }
            currentProcess->state = RUNNING;
        }
        else if (getClk() - last_clock_update >= 1)
        {
            last_clock_update = getClk();
        }
        
    }
    cleanUp();
    rr_active = false;
}

void TwoCPU()
{
    
    initClk();
    initializeQueue(&cpu1_queue);
    initializeQueue(&cpu2_queue);
    if(create_semaphore(&semid) == -1)
    {
        perror("Error in create_semaphore");
        cleanUp();
        exit(1);
    }
    signal(SIGINT, interruptHandler);
    struct schedMsgbuff message;
    struct msqid_ds buf;
    while (1)
    {
        if (generator_done && isEmpty(&cpu1_queue) && isEmpty(&cpu2_queue) && !currentProcess)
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
        while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, !IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("Received process %d at time %d\n", message.mprocess.id, getClk());
            enqueuePCB(&cpu1_queue, message, 0);
            if (!currentProcess)
            {
                dequeuePCB(&cpu1_queue, false, currentProcess);
            }
        }
    }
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
    while (!isEmpty(&cpu1_queue))
    {
        PCB *pcb = dequeueFront(&cpu1_queue);
        if (pcb->pid > 0)
        {
            kill(pcb->pid, SIGKILL);
        }
        free(pcb);
    }
    if (twocpu_active)
    {
        while (!isEmpty(&cpu2_queue))
        {
            PCB *pcb = dequeueFront(&cpu2_queue);
            if (pcb->pid > 0)
            {
                kill(pcb->pid, SIGKILL);
            }
            free(pcb);
        }
    }
    
}


int create_semaphore(int *semid)
{
    *semid = semget(SEMKEY, 1, 0666 | IPC_CREAT);
    if (*semid == -1)
    {
        return -1;
    }
    union Semun semun;
    semun.val = 0;
    if (semctl(*semid, 0, SETVAL, semun) == -1)
    {
        return -1;
    }
    return 0;
}

void interruptHandler()
{
    cleanUp();
    exit(0);
}

void wait_next_clock_tick()
{
    int t = getClk();
    while (getClk() == t)
        ;
}

void sync_pcb_wait(PCB *pcb)
{
    if (!pcb)
        return;
    pcb->waitTime = getClk() - pcb->arrival - (pcb->runTime - pcb->remainingTime);
    if (pcb->waitTime < 0)
        pcb->waitTime = 0;
}

void executeProcess(PCB *block)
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

void enqueuePCB(Queue *queue, struct schedMsgbuff message, bool byPriority)
{
    struct process process = message.mprocess;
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
    if (byPriority)
    {
        enqueueByPriority(&cpu1_queue, block, process.priority);
    }else{
        enqueue(&cpu1_queue, block);
    }
}

void dequeuePCB(Queue *queue, bool overhead, PCB* currentProcess)
{
    currentProcess = peek(queue);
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
            executeProcess(currentProcess);
            logProcess(currentProcess, STARTED, 0, 0);
            printf("[scheduler.c]: Process %d started at time %d\n", currentProcess->id, getClk());
        }
        else
        {
            sync_pcb_wait(currentProcess);
            kill(currentProcess->pid, SIGCONT);
            logProcess(currentProcess, RESUMED, 0, 0);
            printf("[scheduler.c]: Process %d resumed at time %d with remaining time %d\n", currentProcess->id, getClk(), currentProcess->remainingTime);
        }

        dequeue(&cpu1_queue);
        currentProcess->state = RUNNING;
    }
}

// TODO Change logic to work with both two CPU and others.
void processFinished()
{
    int status;
    int finished_pid = wait(NULL);
    if (finished_pid == -1)
    {
        perror("[scheduler.c]: wait failed in processFinished");
        cleanUp();
        exit(1);
    }
    // TODO Match finished_pid to the corresponding PCB in the pcb array, and update that PCB's state and remaining time accordingly.
    
    printf("[scheduler.c]: Received SIGCHLD, process %d finished at time %d\n", currentProcess ? currentProcess->id : -1, getClk());
    int finishTime = getClk();
    if (!currentProcess)
        return;
    currentProcess->remainingTime = 0;
    sync_pcb_wait(currentProcess);
    int TA = finishTime - currentProcess->arrival;
    float WTA = (float)TA / currentProcess->runTime;
    currentProcess->state = FINISHED;
    logProcess(currentProcess, FINISHED, TA, WTA);
    // Reap the finished child process to prevent zombies
    
    printf("[scheduler.c]: Process %d finished at time %d\n", currentProcess->id, finishTime);
    free(currentProcess);
    currentProcess = NULL;
    if (rr_active)
    {
        rr_quantum_remaining = 0;
        rr_switch_overhead = SWITCH_OVERHEAD;
        return;
    }
    dequeuePCB(&cpu1_queue, true, currentProcess);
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

void logProcess(const PCB *pcb, int logState, int TA, float WTA)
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

void endInput()
{
    generator_done = true;
}
