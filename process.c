#include "headers.h"

int remainingtime;
int proc_start;

void preempt()
{
    printf("[process.c]: Received SIGINT, preempted at time: %d with remaining time: %d\n", getClk(), remainingtime);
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
