#include "scheduler.h"
#include "queue.h"


bool generator_done = false;
Queue cpu_queue;
PCB *currentProcess = NULL;
int msgq_id = -1;
int remainingTime = 0;

HashTable pcb_table;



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

void FCFS(){
    initClk();
    initializeQueue(&cpu_queue);
    signal(SIGINT, interruptHandler);
    struct schedMsgbuff message;
    struct msqid_ds buf;
    while (1)
    {
        if (generator_done && isEmpty(&cpu_queue) && !currentProcess)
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
            enqueuePCB(&cpu_queue, message, 0);
            if (!currentProcess)
            {
                dequeuePCB(&cpu_queue, &currentProcess);
            }
        }
    }
}

void TwoCPU(){
    
    // initClk();
    // initializeQueue(&cpu1_queue);
    // initializeQueue(&cpu2_queue);
    // signal(SIGINT, interruptHandler);
    // struct schedMsgbuff message;
    // struct msqid_ds buf;
    // while (1)
    // {
    //     if (generator_done && isEmpty(&cpu1_queue) && isEmpty(&cpu2_queue) && !currentProcess)
    //     {
    //         printf("All processes finished, exiting...\n");
    //         break;
    //     }
    //     else if (generator_done)
    //     {
    //         printf("Generator done, waiting for remaining processes to finish...\n");
    //         pause();
    //         continue;
    //     }
    //     while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, !IPC_NOWAIT | MSG_NOERROR) != -1)
    //     {
    //         printf("Received process %d at time %d\n", message.mprocess.id, getClk());
    //         enqueuePCB(&cpu1_queue, message, 0);
    //         if (!currentProcess)
    //         {
    //             dequeuePCB(&cpu1_queue, false, currentProcess);
    //         }
    //     }
    // }
}


void cleanUp()
{
    printf("[scheduler.c]: Cleaning up scheduler resources...\n");
    if (currentProcess)
    {
        kill(currentProcess->pid, SIGKILL);
        free(currentProcess);
    }
    hash_table_destroy(&pcb_table);
    while (!isEmpty(&cpu_queue))
    {
        PCB *pcb = dequeue(&cpu_queue);
        if (pcb->pid > 0)
        {
            kill(pcb->pid, SIGKILL);
        }
        free(pcb);
    }
    destroyClk(true);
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
    printf("[scheduler.c]: Received SIGINT, cleaning up and terminating scheduler...\n");
    cleanUp();
    exit(0);
}

void wait_next_clock_tick()
{
    static int t;
    t = getClk();
    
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
        exit(1);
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

PCB* enqueuePCB(Queue *queue, struct schedMsgbuff message, bool byPriority)
{
    struct process process = message.mprocess;
    PCB *block = (PCB *)malloc(sizeof(PCB));

    if (!block)
    {
        perror("malloc PCB");
        return NULL;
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
        enqueueByPriority(queue, block, process.priority);
    }else{
        enqueue(queue, block);
    }
    return block;
}

void dequeuePCB(Queue *queue, PCB** currentProcess)
{
    *currentProcess = peek(queue);
    if (*currentProcess)
    {
        if ((*currentProcess)->startTime == -1)
        {
            (*currentProcess)->startTime = getClk();
            sync_pcb_wait(*currentProcess);
            executeProcess(*currentProcess);
            printf("[scheduler.c]: Rehashing PCB with ID %d\n", (*currentProcess)->id);
            hash_table_rehash(&pcb_table, (*currentProcess)->id, (*currentProcess)->pid);
            logProcess(*currentProcess, STARTED, 0, 0);
            printf("[scheduler.c]: Process %d started at time %d\n", (*currentProcess)->id, getClk());
        }
        else
        {
            sync_pcb_wait(*currentProcess);
            kill((*currentProcess)->pid, SIGCONT);
            logProcess(*currentProcess, RESUMED, 0, 0);
            printf("[scheduler.c]: Process %d resumed at time %d with remaining time %d\n", (*currentProcess)->id, getClk(), (*currentProcess)->remainingTime);
        }
        remainingTime = (*currentProcess)->remainingTime;

        dequeue(queue);
        (*currentProcess)->state = RUNNING;
    }
}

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
    PCB *finishedProcess = hash_table_search(&pcb_table, finished_pid);
    if(finishedProcess == NULL)
    {
        printf("[scheduler.c]: Warning: finished process with pid %d not found in PCB table\n", finished_pid);
        return;
    }
    printf("[scheduler.c]: Received SIGCHLD, process %d finished at time %d\n", finishedProcess ? finishedProcess->id : -1, getClk());
    int finishTime = getClk();
    finishedProcess->remainingTime = 0;
    sync_pcb_wait(finishedProcess);
    int TA = finishTime - finishedProcess->arrival;
    float WTA = (float)TA / finishedProcess->runTime;
    finishedProcess->state = FINISHED;
    logProcess(finishedProcess, FINISHED, TA, WTA);
    printf("[scheduler.c]: Process %d finished at time %d\n", finishedProcess->id, finishTime);
    hash_table_delete(&pcb_table, finishedProcess->pid);
    free(currentProcess);
    
    if (rr_active)
    {
        rr_quantum_remaining = 0;
        rr_switch_overhead = SWITCH_OVERHEAD;
        return;
    }
    
    wait_next_clock_tick();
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

int create_process_queue(int key)
{
    int msgid = msgget(key, 0666 | IPC_CREAT);
    if (msgid == -1)
    {
        perror("msgget failed");
        // TODO Clean up any other resources if needed
        destroyClk(true);
        exit(1);
    }
    return msgid;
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
