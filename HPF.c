#include "scheduler.h"

void HPF()
{
    initClk();
    initializeQueue(&cpu_queue);
    initialize_hash_table(&pcb_table, HASH_TABLE_SIZE);
    signal(SIGINT, interruptHandler);
    struct schedMsgbuff message;
    struct msqid_ds buf;
    int most_recent_start_time = getClk();
    int last_clock_tick = getClk();
    bool logged_end_of_generator = false;
    int currentPriority = -1;
    
    while (1)
    {
        if (generator_done && isEmpty(&cpu_queue) && pcb_table.count == 0 && !currentProcess)
        {
            printf("[scheduler.c]: All processes finished, exiting...\n");
            break;
        }
        else if (generator_done && !logged_end_of_generator)
        {
            printf("[scheduler.c]: Generator done, waiting for remaining processes to finish...\n");
            logged_end_of_generator = true;
        }

        if (!generator_done && msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, !IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            do
            {
                printf("[scheduler.c]: Received process %d at time %d\n", message.mprocess.id, getClk());
                PCB* block = enqueuePCB(&cpu_queue, message, 1);
                hash_table_insert(&pcb_table, block);
            } while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, IPC_NOWAIT | MSG_NOERROR) != -1);
            
        }
        
        if (!currentProcess)
        {   
            dequeuePCB(&cpu_queue, &currentProcess);
            most_recent_start_time = getClk();
            last_clock_tick = getClk();
            currentPriority = currentProcess ? currentProcess->priority : -1;
        }
        
        if (currentProcess)
        {
            if (getClk() - last_clock_tick >= 1 && remainingTime > 0)
            {
                last_clock_tick = getClk();
                remainingTime--;
            }
            if (remainingTime <= 0)
            {
                currentProcess = NULL;
                wait_next_clock_tick();
                
                continue;
            }
            PCB *next = peek(&cpu_queue);
            int currentPriority = currentProcess->priority;
            if (next && next->priority < currentPriority)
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
                // Dequeue the next process to run
                wait_next_clock_tick();
            }
        }else if ((getClk() - last_clock_tick) >= 1)
        {
            last_clock_tick = getClk();
        }
    }
}