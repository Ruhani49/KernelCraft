#include "scheduler.h"

void HPF()
{
    initClk();
    initializeQueue(&cpu_queue);
    signal(SIGINT, interruptHandler);
    struct schedMsgbuff message;
    struct msqid_ds buf;
    int most_recent_start_time = getClk();
    bool logged_end_of_generator = false;
    while (1)
    {
        if (generator_done && isEmpty(&cpu_queue) && !currentProcess)
        {
            printf("[scheduler.c]: All processes finished, exiting...\n");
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
        if (!currentProcess)
        {
            
            dequeuePCB(&cpu_queue, false, &currentProcess);
            most_recent_start_time = getClk();
        }
        else
        {
            PCB *next = peek(&cpu_queue);
            if (next && next->priority < currentProcess->priority)
            {
                if (currentProcess->remainingTime - (getClk() - most_recent_start_time) <= 0)
                {
                    continue;
                }
                
                // Preempt the current process and log the preemption event
                printf("[scheduler.c]: Higher priority process %d arrived at time %d, preempting current process %d\n", next->id, getClk(), currentProcess->id);
                kill(currentProcess->pid, SIGINT);
                currentProcess->state = WAITING;
                currentProcess->remainingTime -= (getClk() - most_recent_start_time);
                logProcess(currentProcess, STOPPED, 0, 0);
                // Re-enqueue the preempted process with its original priority
                enqueueByPriority(&cpu_queue, currentProcess, currentProcess->priority);
                currentProcess = NULL;
                // Dequeue the next process to run
                wait_next_clock_tick();
            }
        }
    }
    cleanUp();
}
