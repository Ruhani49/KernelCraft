#include "headers.h"

int remainingtime;

int main(int agrc, char * argv[])
{
    initClk();

    // NOTE Assuming the remainingtime stored at the scheduler is passed to argv[1]
    // Alternatively we could use shared memory to store the remaining time, read it from there and update it as needed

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
    
    // TODO Notify the scheduler that the process has finished and it can be removed from the queue

    return 0;
}
