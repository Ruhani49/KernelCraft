#include "scheduler.h"

int rr_quantum_remaining = 0;
int rr_switch_overhead = 0;
static bool currentProcessDead = false;
void processFinishedRR();

void RR(int quantum)
{
    int logged_end_of_generator = false;
    int last_clock_tick = 1;
    initClk();
    initializeQueue(&cpu_queue);
    initialize_hash_table(&pcb_table, HASH_TABLE_SIZE);
    signal(SIGINT, interruptHandler);
    signal(SIGCHLD, processFinishedRR);

    struct schedMsgbuff message;

    while (1)
    {

        // Gets number of remaining messages from generator
        while (msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            printf("[scheduler.c]: Received process %d at time %d\n", message.mprocess.id, getClk());
            enqueuePCB(&cpu_queue, message, 0);
        }

        if (generator_done && isEmpty(&cpu_queue) && !currentProcess && rr_switch_overhead == 0)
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

        // context switch overhead between processes
        if (rr_switch_overhead > 0)
        {
            if (getClk() - last_clock_tick >= 1)
            {
                printf("[scheduler.c]: Context switch overhead at time %d\n", getClk());
                last_clock_tick = getClk();
                rr_switch_overhead--;
            }
            continue;
        }

        if (currentProcess)
        {
            if (getClk() - last_clock_tick >= 1)
            {
                last_clock_tick = getClk();
                rr_quantum_remaining--;
                printf("[scheduler.c]: Decrementing time quantum for process %d at time %d to be %d\n", currentProcess->id, getClk(), rr_quantum_remaining);
                if (remainingTime > 0)
                {
                    remainingTime--;
                }
            }

            if (currentProcessDead)
            {
                logDeath(currentProcess);
                hash_table_delete(&pcb_table, currentProcess->pid);
                free(currentProcess);
                currentProcessDead = false;
                currentProcess = NULL;
                rr_quantum_remaining = 0;
                rr_switch_overhead = SWITCH_OVERHEAD;
                continue;
            }
            else if (remainingTime <= 0)
            {
                continue;
            }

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
                    // No other process is waiting, just reset the quantum
                    rr_quantum_remaining = quantum;
                }
            }
        }
        else if (!currentProcess && !isEmpty(&cpu_queue))
        {
            PCB *next = dequeue(&cpu_queue);
            currentProcess = next;
            rr_quantum_remaining = quantum;
            sync_pcb_wait(currentProcess);
            if (currentProcess->startTime == -1)
            {
                currentProcess->startTime = getClk();
                executeProcess(currentProcess);

                if (currentProcess->pid > 0)
                {
                    printf("[scheduler.c]: Process %d started at time %d\n", currentProcess->id, getClk());
                    hash_table_insert(&pcb_table, currentProcess);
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
            remainingTime = currentProcess->remainingTime;
            currentProcess->state = RUNNING;
        }
        else if (getClk() - last_clock_tick >= 1)
        {
            last_clock_tick = getClk();
        }
    }
}

void processFinishedRR()
{
    int status;
    int finished_pid = waitpid(-1, &status, WNOHANG);
    if (finished_pid <= 0)
        return;
    printf("[scheduler.c]: Received SIGCHLD, process with PID %d finished at time %d\n", finished_pid, getClk());

    currentProcessDead = true;
    return;
}
