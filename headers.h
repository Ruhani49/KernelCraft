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
#define SHRTKEY 305
#define SEMKEY 310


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
/// @param msgid Pointer to store the ID of the existing message queue
/// @return Status of the message queue retrieval (0 for success, -1 for failure)
int get_scheduler_queue(int* msgid)
{
    *msgid = msgget(MQKEY, 0444);
    if (*msgid == -1)
    {
        perror("msgget failed");
        return -1;
    }
    return 0;
}

/// @brief Creates a shared memory segment to store the remaining time of the currently running process, allowing the scheduler to preempt it and update the remaining time as needed
/// @param shmid Pointer to store the ID of the created shared memory segment
/// @return Status of the shared memory creation (0 for success, -1 for failure)
int create_shared_rem_time(int * shmid)
{
    *shmid = shmget(SHRTKEY, 4, 0666 | IPC_CREAT);
    if (*shmid == -1)
    {
        perror("shmget failed");
        return -1;
    }
    return 0;
}

/// @brief Gets the ID of the existing shared memory segment for the remaining time of the currently running process, allowing the process to read its remaining time and update it as needed
/// @param shmid Pointer to store the ID of the existing shared memory segment
/// @return Status of the shared memory retrieval (0 for success, -1 for failure)
int get_shared_rem_time(int* shmid)
{
    *shmid = shmget(SHRTKEY, 4, 0444);
    if ((int)*shmid == -1)
    {
        perror("shmget failed");
        return -1;
    }
    return 0;
}


union Semun
{
    int val;
};

/// @brief Creates a semaphore with the specified initial value
/// @return Status of the semaphore creation (0 for success, -1 for failure)
int create_semaphore()
{
    int semid = semget(SEMKEY, 1, 0666 | IPC_CREAT);
    if (semid == -1)
    {
        perror("Error in create sem");
        return -1;
    }
    union Semun semun;
    semun.val = 0;
    if (semctl(semid, 0, SETVAL, semun) == -1)
    {
        perror("Error in create_semaphore()");
        return -1;
    }
    return 0;
}

/// @brief Gets the ID of the existing semaphore for synchronizing access to the remaining time shared memory segment, allowing the scheduler and processes to coordinate access to it
/// @param semid Pointer to store the ID of the existing semaphore
/// @return Status of the semaphore retrieval (0 for success, -1 for failure)
int get_semaphore(int* semid)
{
    *semid = semget(SEMKEY, 1, 0444);
    if (*semid == -1)
    {
        perror("Error in get_semaphore()");
        return -1;
    }
    return 0;
}

/// @brief Decrements the specified semaphore by 1, blocking if the semaphore value is 0 or less
/// @param semid semaphore set ID
/// @param sem_num semaphore number in the set
/// @return Status of the semaphore operation (0 for success, -1 for failure)
int down(int semid, int sem_num)
{
    struct sembuf op;
    
    op.sem_num = sem_num;
    op.sem_op = -1;
    op.sem_flg = !IPC_NOWAIT;
    
    if (semop(semid, &op, 1) == -1)
    {
        perror("Error in down()");
        return -1;
    }
    return 0;
}

/// @brief Increments the specified semaphore by 1
/// @param semid semaphore set ID
/// @param sem_num semaphore number in the set
/// @return Status of the semaphore operation (0 for success, -1 for failure)
int up(int semid, int sem_num)
{
    struct sembuf op;
    
    op.sem_num = sem_num;
    op.sem_op = 1;
    op.sem_flg = !IPC_NOWAIT;
    
    if (semop(semid, &op, 1) == -1)
    {
        perror("Error in up()");
        return -1;
    }
    return 0;
}
