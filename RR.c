#include "scheduler.h"

int rr_quantum_remaining = 0;
int rr_switch_overhead = 0;
int mem_req_msgq_id = -1;
static bool currentProcessDead = false;
static bool memory_access = false;
static int last_preemption_check = 0;
static int last_blocked_check = 0;
static int last_clock_tick = 0;
static int quantum_num = 0;
Queue blocked_queue;

static void processFinishedRR(int signum);
static void allocateProcessRR(PCB *pcb);
static PCB *enqueuePCBRR(Queue *queue, struct schedMsgbuff message, bool byPriority);

static void cleanUpRR();
static void drainIncomingMessages(void);
static bool handleExitAndGeneratorDoneLog(bool *logged_end_of_generator);
static bool handleContextSwitchOverhead();
static void handleCurrentProcess(int quantum, int clearance_quantum);
static void dispatchNextProcess(int quantum);
static void handleBlockedQueue(void);
static void handleIdleTick();
static void drainIncomingRequests();
static void checkForNRUReset(int clearance_quantum);
void RR(int quantum, int clearance_quantum)
{
    bool logged_end_of_generator = false;
    last_clock_tick = 1;

    initClk();
    initializeQueue(&cpu_queue);
    initializeQueue(&blocked_queue);
    initialize_memory();
    mem_req_msgq_id = create_message_queue(MEMREQ_MQ_KEY);
    initialize_hash_table(&pcb_table, HASH_TABLE_SIZE);
    signal(SIGINT, interruptHandler);
    signal(SIGCHLD, processFinishedRR);
    signal(SIGINT, cleanUpRR);

    while (1)
    {
        if (handleExitAndGeneratorDoneLog(&logged_end_of_generator))
            break;

        drainIncomingMessages();
        drainIncomingRequests();
        handleBlockedQueue();

        if (handleContextSwitchOverhead())
            continue;

        if (currentProcess)
        {
            handleCurrentProcess(quantum, clearance_quantum);
            last_preemption_check = getClk();
        }
        else if (!isEmpty(&cpu_queue))
        {
            dispatchNextProcess(quantum);
            last_preemption_check = getClk();
        }
        else if (!currentProcess)
        {
            last_preemption_check = getClk();
        }
        else
        {
            handleIdleTick();
        }
    }
}

static void handleBlockedQueue(void)
{
    if (last_preemption_check != getClk())
        return;
    last_blocked_check = getClk();
    while (!isEmpty(&blocked_queue))
    {
        PCB *pcb = peek(&blocked_queue);

        if (!pcb || pcb->blocked_until > getClk())
            break;

        dequeue(&blocked_queue);
        logMemory(MEM_DISK_LOAD, pcb->id, pcb->base + physical_memory[pcb->pending_frame_number].page_num, pcb->pending_frame_number);
        pcb->blocked_until = -1;
        pcb->state = WAITING;
        enqueue(&cpu_queue, pcb);
    }
}

static void drainIncomingRequests()
{
    struct memReqMsgbuff message;
    if (currentProcess)
    {
        while (msgrcv(mem_req_msgq_id, &message, sizeof(message) - sizeof(long), currentProcess->id, IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("[scheduler.c]: Received memory request from process %d at time %d (address=%d, op=%c)\n",
                   message.mrequest.process_id,
                   getClk(),
                   message.mrequest.address,
                   message.mrequest.op);
            int frame_to_load;
            int penalty = process_memory_request(currentProcess, message.mrequest.address, message.mrequest.op == 'w', &frame_to_load);
            memory_access = true;
            last_clock_tick = getClk();
            if (penalty > 0)
            {
                currentProcess->blocked_until = getClk() + penalty + 1;
                currentProcess->pending_frame_number = frame_to_load;
                currentProcess->state = BLOCKED;
            }
        }
    }
}

static void drainIncomingMessages(void)
{
    if (last_preemption_check != getClk() || last_blocked_check != getClk())
        return;
    struct schedMsgbuff message;
    while (msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, IPC_NOWAIT | MSG_NOERROR) != -1)
    {
        printf("[scheduler.c]: Received process %d at time %d\n", message.mprocess.id, getClk());
        enqueuePCBRR(&cpu_queue, message, false);
    }
}

static bool handleContextSwitchOverhead()
{
    if (rr_switch_overhead <= 0)
        return false;

    if (getClk() - last_clock_tick >= 1)
    {
        printf("[scheduler.c]: Context switch overhead at time %d\n", getClk());
        last_clock_tick = getClk();
        rr_switch_overhead--;
    }
    return true;
}

static void handleCurrentProcess(int quantum, int clearance_quantum)
{

    if (memory_access)
    {
        if (getClk() - last_clock_tick >= 1) // Memory access penalty time
        {
            printf("[scheduler.c]: Handling memory access for process %d at time %d\n", currentProcess->id, getClk());
            last_clock_tick = getClk();
            rr_quantum_remaining--;
            remainingTime--;
            memory_access = false;
            if (currentProcess->state == BLOCKED)
            {
                // Process is blocked due to memory access, move it to blocked queue
                printf("[scheduler.c]: Process %d blocked due to memory access penalty until time %d\n", currentProcess->id, currentProcess->blocked_until);
                logProcess(currentProcess, BLOCKED, 0, 0);
                currentProcess->remainingTime = remainingTime;
                enqueueByPriority(&blocked_queue, currentProcess, currentProcess->blocked_until);
                currentProcess = NULL;
                rr_switch_overhead = SWITCH_OVERHEAD;
                rr_quantum_remaining = 0;
                quantum_num++;
                checkForNRUReset(clearance_quantum);
                return;
            }
            else
            {
                // Process had a memory access but is not blocked
                printf("[scheduler.c]: Memory request for process %d completed at time %d\n", currentProcess->id, getClk());
                if (kill(currentProcess->pid, SIGCONT) == -1)
                    perror("kill SIGCONT");
            }
        }
        else
        {
            return;
        }
    }
    if (getClk() - last_clock_tick >= 1)
    {
        last_clock_tick = getClk();
        rr_quantum_remaining--;
        printf("[scheduler.c]: Decrementing time quantum for process %d at time %d to be %d\n",
               currentProcess->id, getClk(), rr_quantum_remaining);
        if (remainingTime > 0)
            remainingTime--;
    }

    if (currentProcessDead)
    {
        // process has signaled its death
        logDeath(currentProcess);
        hash_table_delete(&pcb_table, currentProcess->pid);
        free_process_memory(currentProcess);
        free(currentProcess);
        currentProcess = NULL;
        currentProcessDead = false;
        rr_quantum_remaining = 0;
        rr_switch_overhead = SWITCH_OVERHEAD;
        quantum_num++;
        checkForNRUReset(clearance_quantum);
        return;
    }

    if (remainingTime <= 0)
        return;

    if (rr_quantum_remaining <= 0)
    {
        if (!isEmpty(&cpu_queue))
        {
            printf("[scheduler.c]: Time quantum expired for process %d at time %d\n", currentProcess->id, getClk());
            kill(currentProcess->pid, SIGSTOP);
            currentProcess->remainingTime = remainingTime;
            sync_pcb_wait(currentProcess);
            logProcess(currentProcess, STOPPED, 0, 0);
            enqueue(&cpu_queue, currentProcess);
            currentProcess = NULL;
            rr_switch_overhead = SWITCH_OVERHEAD;
            rr_quantum_remaining = 0;
            quantum_num++;
            checkForNRUReset(clearance_quantum);
        }
        else
        {
            rr_quantum_remaining = quantum;
            quantum_num++; 
            checkForNRUReset(clearance_quantum);
        }
    }
}

static void dispatchNextProcess(int quantum)
{
    PCB *next = dequeue(&cpu_queue);
    currentProcess = next;
    rr_quantum_remaining = quantum;

    sync_pcb_wait(currentProcess);
    if (currentProcess->startTime == -1)
    {
        // First time this process is started, allocate memory and start it
        allocate_initial_process_memory(currentProcess);
        currentProcess->startTime = getClk();
        up(currentProcess->semId, 0);
        printf("[scheduler.c]: Process %d started at time %d\n", currentProcess->id, getClk());
        logProcess(currentProcess, STARTED, 0, 0);
    }
    else
    {
        drainIncomingRequests(); // Check for any leftover requests before resuming
        logProcess(currentProcess, RESUMED, 0, 0);
        printf("[scheduler.c]: Resuming process %d at time %d with remaining time %d\n", currentProcess->id, getClk(), currentProcess->remainingTime);
        if (memory_access)
        {
            // Process accessed memory request just before being preempted
            remainingTime = currentProcess->remainingTime;
            if (currentProcess->state != BLOCKED)
                currentProcess->state = RUNNING;
            return;
        }
        else if (currentProcess->pending_frame_number >= 0)
        {
            // Process was blocked due to memory access and has a pending frame to load.
            printf("[scheduler.c]: Process %d resuming from blocked state due to memory access at time %d\n", currentProcess->id, getClk());
            unreserve_frame(currentProcess->pending_frame_number);
            currentProcess->pending_frame_number = -1;
            if (kill(currentProcess->pid, SIGCONT) == -1)
                perror("kill SIGCONT");
        }
        else
        {
            // Normal resume after preemption
            printf("[scheduler.c]: Sending SIGCONT to process %d at time %d\n", currentProcess->id, getClk());
            if (kill(currentProcess->pid, SIGCONT) == -1)
                perror("kill SIGCONT");
        }
    }

    remainingTime = currentProcess->remainingTime;
    currentProcess->state = RUNNING;
}

static void handleIdleTick()
{
    if (getClk() - last_clock_tick >= 1)
        last_clock_tick = getClk();
}

static void processFinishedRR(int signum)
{
    (void)signum;

    int status;
    int finished_pid;

    while ((finished_pid = waitpid(-1, &status, WNOHANG)) > 0)
    {
        if (currentProcess != NULL && finished_pid == currentProcess->pid)
        {
            currentProcessDead = true;
        }

        PCB *finished_process = hash_table_search(&pcb_table, finished_pid);

        printf("[scheduler.c]: Received SIGCHLD, process with ID %d PID %d finished at time %d\n",
               finished_process ? finished_process->id : -1,
               finished_pid, getClk());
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
    block->pending_frame_number = -1;
    create_semaphore(&block->semId, 1);
    allocateProcessRR(block);
    if (byPriority)
        enqueueByPriority(queue, block, process.priority);
    else
        enqueue(queue, block);

    return block;
}

void cleanUpRR()
{
    printf("[scheduler.c]: Cleaning up scheduler resources...\n");
    if (currentProcess)
    {
        kill(currentProcess->pid, SIGKILL);
        semctl(currentProcess->semId, 0, IPC_RMID);
        free(currentProcess);
    }
    hash_table_destroy(&pcb_table);
    while (!isEmpty(&cpu_queue))
    {
        PCB *pcb = dequeue(&cpu_queue);
        if (pcb->pid > 0)
        {
            kill(pcb->pid, SIGKILL);
            semctl(pcb->semId, 0, IPC_RMID);
        }
        free(pcb);
    }
    while (!isEmpty(&blocked_queue))
    {
        PCB *pcb = dequeue(&blocked_queue);
        if (pcb->pid > 0)
        {
            kill(pcb->pid, SIGKILL);
            semctl(pcb->semId, 0, IPC_RMID);
        }
        free(pcb);
    }
    destroyClk(true);
    msgctl(mem_req_msgq_id, IPC_RMID, NULL);
}

static bool handleExitAndGeneratorDoneLog(bool *logged_end_of_generator)
{
    if (generator_done && isEmpty(&blocked_queue) && isEmpty(&cpu_queue) && !currentProcess && rr_switch_overhead == 0)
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

static void checkForNRUReset(int clearance_quantum)
{
    static int last_cleared_tick = 0;
    if (quantum_num % clearance_quantum == 0 && getClk() - last_cleared_tick >= 1)
    {
        reset_nru_bits();
        last_cleared_tick = getClk();
        printf("[scheduler.c]: Cleared NRU bits at time %d\n", getClk());
    }
}
