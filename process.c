#include "headers.h"

int remainingtime;

void preempt()
{
    int shmid = get_shared_rem_time();
    int *rem_time = (int *) shmat(shmid, (void *)0, 0);
    if ((int)rem_time == -1)
    {
        perror("shmat failed");
        exit(1);
    }
    *rem_time = remainingtime;
    shmdt(rem_time);
    pause();
}

void cont()
{
    return;
}

int main(int agrc, char * argv[])
{
    initClk();
    signal(SIGCONT, cont);
    signal(SIGINT, preempt);
    

    remainingtime = atoi(argv[1]);
    int proc_start = getClk();
    while (remainingtime > 0)
    {
        if (getClk() - proc_start >= 1)
        {
            remainingtime--;
            proc_start = getClk();
        }
    }
    
    destroyClk(false);
    
    kill(getppid(), SIGUSR1);
    return 0;
}
