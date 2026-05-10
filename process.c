#include "headers.h"

int remainingtime;
int proc_start;

void preempt()
{
    printf("[process.c]: Received SIGUSR1, preempted at time: %d with remaining time: %d\n", getClk(), remainingtime);
    pause();
}

void cont()
{
    proc_start = getClk();
    printf("[process.c]: Received SIGCONT, resuming execution at time: %d with remaining time: %d\n", getClk(), remainingtime);
    return;
}

int main(int agrc, char * argv[])
{
    int semid = atoi(argv[2]);
    down(semid, 0);
    initClk();
    semctl(semid, 0, IPC_RMID);
    signal(SIGUSR1, preempt);
    signal(SIGCONT, cont);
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
    

    exit(0);
    return 0;
}
