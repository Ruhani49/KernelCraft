#include "scheduler.h"

void processFinishedHPF();
void logDeath(PCB *pcb);
static int cycle_tick = -1;
void generatorCycleDone()
{
    cycle_tick = getClk();
}
static bool currentProcessDead;

void HPF()
{
    initClk();
    initializeQueue(&cpu_queue);
    initialize_hash_table(&pcb_table, HASH_TABLE_SIZE);
    signal(SIGCHLD, processFinishedHPF);
    signal(SIGINT, interruptHandler);
    signal(SIGUSR1, generatorCycleDone);
    struct schedMsgbuff message;
    struct msqid_ds buf;
    int most_recent_start_time = getClk();
    int last_clock_tick = getClk();
    bool logged_end_of_generator = false;
    int currentPriority = -1;
    currentProcessDead = false;
    int switch_overhead = 0;
    while (1)
    {
        if (generator_done && isEmpty(&cpu_queue) && pcb_table.count == 0 && !currentProcess)
        {
            printf("[scheduler.c]: All processes finished, exiting...\n");
            generatePerfFile("scheduler.perf", &global_metrics, getClk());
            freePerfMetrics(&global_metrics);
            break;
        }
        else if (generator_done && !logged_end_of_generator)
        {
            printf("[scheduler.c]: Generator done, waiting for remaining processes to finish...\n");
            logged_end_of_generator = true;
        }
        
        while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("[scheduler.c]: Received process %d at time %d\n", message.mprocess.id, getClk());
            enqueuePCB(&cpu_queue, message, 1);
            
        }

        if (switch_overhead > 0)
        {
            if (getClk() - last_clock_tick >= 1)
            {
                switch_overhead--;
            }
            continue;
        }

        
        if (!currentProcess && !isEmpty(&cpu_queue) && ((cycle_tick == getClk()) || generator_done))
        {
            dequeuePCB(&cpu_queue, &currentProcess);
            most_recent_start_time = getClk();
            last_clock_tick = getClk();
            currentProcessDead = false;
            currentPriority = currentProcess->priority;
            
        }
        
        if (currentProcess)
        {
            if (getClk() - last_clock_tick >= 1 && remainingTime > 0)
            {
                last_clock_tick = getClk();
                remainingTime--;
            }
            if (currentProcessDead)
            {
                logDeath(currentProcess);
                hash_table_delete(&pcb_table, currentProcess->pid);
                free(currentProcess);
                currentProcess = NULL;
                remainingTime = 0;
                last_clock_tick = getClk();
                switch_overhead = SWITCH_OVERHEAD;
                continue;
            }
            else if (remainingTime <= 0)
            {
                continue;
            }

            PCB *next = peek(&cpu_queue);
            if (next && ((cycle_tick == getClk()) || generator_done) && next->priority < currentPriority)
            {
                // Preempt the current process and log the preemption event
                printf("[scheduler.c]: Higher priority process %d arrived at time %d, preempting current process %d\n", next->id, getClk(), currentProcess->id);
                kill(currentProcess->pid, SIGUSR1);
                currentProcess->state = WAITING;
                currentProcess->remainingTime -= (getClk() - most_recent_start_time);
                logProcess(currentProcess, STOPPED, 0, 0);
                // Re-enqueue the preempted process with its original priority
                enqueueByPriority(&cpu_queue, currentProcess, currentProcess->priority);
                currentProcess = NULL;
                last_clock_tick = getClk();
                switch_overhead = SWITCH_OVERHEAD;
            }
        }else if ((getClk() - last_clock_tick) >= 1)
        {
            last_clock_tick = getClk();
        }

        
    }
}



void processFinishedHPF()
{
    int status;
    int finished_pid = waitpid(-1, &status, WNOHANG);
    if (finished_pid <= 0)
        return;
    printf("[scheduler.c]: Received SIGCHLD, process with PID %d finished at time %d\n", finished_pid, getClk());

    currentProcessDead = true;
    
}

void logDeath(PCB *pcb)
{
    int finishTime = getClk();
    pcb->remainingTime = 0;
    sync_pcb_wait(pcb);
    int TA = finishTime - pcb->arrival;
    float WTA = (float)TA / pcb->runTime;
    pcb->state = FINISHED;
    addProcessMetrics(&global_metrics, pcb->runTime, pcb->waitTime, WTA);
    logProcess(pcb, FINISHED, TA, WTA);
}