#include "headers.h"

int remainingtime;
int proc_start;

/// @brief Updates the remaining time in the shared memory segment.
void update_shm()
{
    int shmid;
    if(get_shared_rem_time(&shmid) == -1)
    {
        destroyClk(false);
        exit(1);
    }
    
    int *shmaddr = (int *) shmat(shmid, (void *)0, 0);
    *shmaddr = remainingtime;
    printf("[process.c]: Updated shared memory with remaining time: %d\n", remainingtime);
    shmdt(shmaddr);
}

/// @brief Unlocks the shared memory segment by incrementing the semaphore
void unlock_shm(){
    int semid;
    if (!(get_semaphore(&semid) == 0 && up(semid, 0) == 0))
    {
        destroyClk(false);
        exit(1);
    }
    printf("[process.c]: Unlocked shared memory semaphore\n");
}

void preempt()
{

    update_shm();
    unlock_shm();
    pause();
}

void cont()
{
    printf("[process.c]: Received SIGCONT, resuming execution at time: %d with remaining time: %d\n", getClk(), remainingtime);
    proc_start = getClk();
    return;
}

int main(int agrc, char * argv[])
{
    initClk();
    signal(SIGCONT, cont);
    signal(SIGINT, preempt);
    remainingtime = atoi(argv[1]);
    proc_start = getClk();
    while (remainingtime > 0)
    {
        if (getClk() - proc_start >= 1)
        {
            remainingtime--;
            proc_start = getClk();
        }
    }
    printf("[process.c]: Process finished execution, at time: %d\n", getClk());
    destroyClk(false);
    
    kill(getppid(), SIGUSR1);
    return 0;
}
