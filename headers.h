#include <stdio.h>      //if you don't use scanf/printf change this include
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/msg.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>

typedef short bool;
#define true 1
#define false 0
#define MQKEY 245
#define SHKEY 300
#define SHRTKEY 300


///==============================
//don't mess with this variable//
int * shmaddr;                 //
//===============================



int getClk()
{
    return *shmaddr;
}


/*
 * All process call this function at the beginning to establish communication between them and the clock module.
 * Again, remember that the clock is only emulation!
*/
void initClk()
{
    int shmid = shmget(SHKEY, 4, 0444);
    while ((int)shmid == -1)
    {
        //Make sure that the clock exists
        printf("Wait! The clock not initialized yet!\n");
        sleep(1);
        shmid = shmget(SHKEY, 4, 0444);
    }
    shmaddr = (int *) shmat(shmid, (void *)0, 0);
}


/*
 * All process call this function at the end to release the communication
 * resources between them and the clock module.
 * Again, Remember that the clock is only emulation!
 * Input: terminateAll: a flag to indicate whether that this is the end of simulation.
 *                      It terminates the whole system and releases resources.
*/

void destroyClk(bool terminateAll)
{
    shmdt(shmaddr);
    if (terminateAll)
    {
        killpg(getpgrp(), SIGINT);
    }
}


/// @brief Struct to hold the process information read from the input file
struct process
{
    int id;
    int arrival_time;
    int run_time;
    int priority;
};



/// @brief Gets the ID of the existing message queue for the scheduler to receive process information upon process arrival
/// @return The ID of the existing message queue
int get_scheduler_queue()
{
    int msgid = msgget(MQKEY, 0444);
    if (msgid == -1)
    {
        perror("msgget failed");
        exit(1);
    }
    return msgid;
}

/// @brief Creates a shared memory segment to store the remaining time of the currently running process, allowing the scheduler to preempt it and update the remaining time as needed
/// @return The ID of the created shared memory segment
int create_shared_rem_time()
{
    int shmid = shmget(SHRTKEY, 4, 0666 | IPC_CREAT);
    if (shmid == -1)
    {
        perror("shmget failed");
        exit(1);
    }
    return shmid;
}

/// @brief Gets the ID of the existing shared memory segment for the remaining time of the currently running process, allowing the process to read its remaining time and update it as needed
/// @return The ID of the existing shared memory segment
int get_shared_rem_time()
{
    int shmid = shmget(SHRTKEY, 4, 0444);
    if ((int)shmid == -1)
    {
        perror("shmget failed");
        exit(1);
    }
    return shmid;
}
