#include "scheduler.h"

void HPF()
{
    initClk();
    initializeQueue(&cpu_queue);
    signal(SIGINT, interruptHandler);
    struct schedMsgbuff message;
    struct msqid_ds buf;
    int most_recent_start_time = getClk();
    while (1)
    {
        if (generator_done && isEmpty(&cpu_queue) && !currentProcess)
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
            enqueuePCB(&cpu_queue, message, 1);
            if (!currentProcess)
            {
                dequeuePCB(&cpu_queue, false, currentProcess);
            }
            else
            {
                PCB *next = peek(&cpu_queue);
                if (next && next->priority < currentProcess->priority)
                {
                    if (currentProcess->runTime - (getClk() - most_recent_start_time) <= 0)
                    {
                        continue;
                    }
                    // Preempt the current process and log the preemption event
                    kill(currentProcess->pid, SIGINT);
                    currentProcess->state = WAITING;
                    currentProcess->remainingTime = currentProcess->runTime - (getClk() - most_recent_start_time);
                    sync_pcb_wait(currentProcess);
                    logProcess(currentProcess, STOPPED, 0, 0);
                    printf("[scheduler.c]: Process %d preempted at time %d\n", currentProcess->id, getClk());
                    // Re-enqueue the preempted process with its original priority
                    enqueueByPriority(&cpu_queue, currentProcess, currentProcess->priority);
                    // Dequeue the next process to run
                    most_recent_start_time = getClk();
                    dequeuePCB(&cpu_queue, true, currentProcess);
                }
            }
        }
    }
    cleanUp();
}
