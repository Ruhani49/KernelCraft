#include "scheduler.h"

int rr_quantum_remaining = 0;
int rr_switch_overhead = 0;
static bool currentProcessDead = false;

static void processFinishedRR(int signum);
static void allocateProcessRR(PCB *pcb);
static PCB *enqueuePCBRR(Queue *queue, struct schedMsgbuff message, bool byPriority);

static void drainIncomingMessages(void);
static bool handleExitAndGeneratorDoneLog(bool *logged_end_of_generator);
static bool handleContextSwitchOverhead(int *last_clock_tick);
static bool handleCurrentProcess(int *last_clock_tick, int quantum);
static void dispatchNextProcess(int quantum);
static void handleIdleTick(int *last_clock_tick);

void RR(int quantum, int clearance_quantum)
{
    (void)clearance_quantum;
    bool logged_end_of_generator = false;
    int last_clock_tick = 1;

    initClk();
    initializeQueue(&cpu_queue);
    initialize_memory();
    initialize_hash_table(&pcb_table, HASH_TABLE_SIZE);
    signal(SIGINT, interruptHandler);
    signal(SIGCHLD, processFinishedRR);

    while (1)
    {
        drainIncomingMessages();

        if (handleExitAndGeneratorDoneLog(&logged_end_of_generator))
            break;

        if (handleContextSwitchOverhead(&last_clock_tick))
            continue;

        if (currentProcess)
        {
            if (handleCurrentProcess(&last_clock_tick, quantum))
                continue;
        }
        else if (!isEmpty(&cpu_queue))
        {
            dispatchNextProcess(quantum);
        }
        else
        {
            handleIdleTick(&last_clock_tick);
        }
    }
}

static void drainIncomingMessages(void)
{
    struct schedMsgbuff message;
    while (msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, IPC_NOWAIT | MSG_NOERROR) != -1)
    {
        printf("[scheduler.c]: Received process %d at time %d\n", message.mprocess.id, getClk());
        enqueuePCBRR(&cpu_queue, message, false);
    }
}

static bool handleExitAndGeneratorDoneLog(bool *logged_end_of_generator)
{
    if (generator_done && isEmpty(&cpu_queue) && !currentProcess && rr_switch_overhead == 0)
    {
        printf("[scheduler.c]: All processes finished, exiting...\n");
        generatePerfFile("scheduler.perf", &global_metrics, getClk());
        freePerfMetrics(&global_metrics);
        return true;
    }

    if (generator_done && !(*logged_end_of_generator))
    {
        printf("[scheduler.c]: Generator done, waiting for remaining processes to finish...\n");
        *logged_end_of_generator = true;
    }

    return false;
}

static bool handleContextSwitchOverhead(int *last_clock_tick)
{
    if (rr_switch_overhead <= 0)
        return false;

    if (getClk() - *last_clock_tick >= 1)
    {
        printf("[scheduler.c]: Context switch overhead at time %d\n", getClk());
        *last_clock_tick = getClk();
        rr_switch_overhead--;
    }
    return true;
}

static bool handleCurrentProcess(int *last_clock_tick, int quantum)
{
    if (getClk() - *last_clock_tick >= 1)
    {
        *last_clock_tick = getClk();
        rr_quantum_remaining--;
        printf("[scheduler.c]: Decrementing time quantum for process %d at time %d to be %d\n",
               currentProcess->id, getClk(), rr_quantum_remaining);
        if (remainingTime > 0)
            remainingTime--;
    }

    if (currentProcessDead)
    {
        logDeath(currentProcess);
        hash_table_delete(&pcb_table, currentProcess->pid);
        free(currentProcess);
        currentProcess = NULL;
        currentProcessDead = false;
        rr_quantum_remaining = 0;
        rr_switch_overhead = SWITCH_OVERHEAD;
        return true;
    }

    if (remainingTime <= 0)
        return true;

    if (rr_quantum_remaining <= 0)
    {
        if (!isEmpty(&cpu_queue))
        {
            printf("[scheduler.c]: Time quantum expired for process %d at time %d\n", currentProcess->id, getClk());
            kill(currentProcess->pid, SIGUSR1);
            currentProcess->remainingTime = remainingTime;
            sync_pcb_wait(currentProcess);
            logProcess(currentProcess, STOPPED, 0, 0);
            enqueue(&cpu_queue, currentProcess);
            currentProcess = NULL;
            rr_switch_overhead = SWITCH_OVERHEAD;
            rr_quantum_remaining = 0;
        }
        else
        {
            rr_quantum_remaining = quantum;
        }
    }

    return false;
}

static void dispatchNextProcess(int quantum)
{
    PCB *next = dequeue(&cpu_queue);
    currentProcess = next;
    rr_quantum_remaining = quantum;

    sync_pcb_wait(currentProcess);
    if (currentProcess->startTime == -1)
    {
        currentProcess->startTime = getClk();
        up(currentProcess->semId, 0);
        printf("[scheduler.c]: Process %d started at time %d\n", currentProcess->id, getClk());
        logProcess(currentProcess, STARTED, 0, 0);
    }
    else
    {
        logProcess(currentProcess, RESUMED, 0, 0);
        if (kill(currentProcess->pid, SIGCONT) == -1)
            perror("kill SIGCONT");
    }

    remainingTime = currentProcess->remainingTime;
    currentProcess->state = RUNNING;
}

static void handleIdleTick(int *last_clock_tick)
{
    if (getClk() - *last_clock_tick >= 1)
        *last_clock_tick = getClk();
}

static void processFinishedRR(int signum)
{
    (void)signum;
    int status;
    int finished_pid;

    while ((finished_pid = waitpid(-1, &status, WNOHANG)) > 0)
    {
        printf("[scheduler.c]: Received SIGCHLD, process with PID %d finished at time %d\n", finished_pid, getClk());
        currentProcessDead = true;
    }
}

static void allocateProcessRR(PCB *block)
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
        char remainingTimeStr[16];
        char semIdStr[16];
        char idStr[16];
        snprintf(remainingTimeStr, sizeof(remainingTimeStr), "%d", block->remainingTime);
        snprintf(semIdStr, sizeof(semIdStr), "%d", block->semId);
        snprintf(idStr, sizeof(idStr), "%d", block->id);
        execl("./processRR.out", "./processRR.out", remainingTimeStr, semIdStr, idStr, (char *)NULL);
        perror("execl processRR.out");
        exit(1);
    }

    block->pid = pid;
    hash_table_insert(&pcb_table, block);
}

static PCB *enqueuePCBRR(Queue *queue, struct schedMsgbuff message, bool byPriority)
{
    struct process process = message.mprocess;
    PCB *block = (PCB *)malloc(sizeof(PCB));
    if (!block)
    {
        perror("malloc PCB");
        return NULL;
    }

    block->startTime = -1;
    block->base = process.base;
    block->limit = process.limit;
    block->remainingTime = process.run_time;
    block->runTime = process.run_time;
    block->waitTime = 0;
    block->state = WAITING;
    block->arrival = process.arrival_time;
    block->id = process.id;
    block->priority = process.priority;
    block->blocked_until = -1;
    create_semaphore(&block->semId);

    allocateProcessRR(block);
    if (byPriority)
        enqueueByPriority(queue, block, process.priority);
    else
        enqueue(queue, block);

    return block;
}