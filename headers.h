#ifndef HEADERS_H
#define HEADERS_H

#include <stdio.h> //if you don't use scanf/printf change this include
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
#define MQ1KEY 305
#define MQ2KEY 310
#define MQ3KEY 315
#define SH2KEY 320
#define MEMREQ_MQ_KEY 900

///==============================
// don't mess with this variable//
extern int *shmaddr; //
//===============================

int getClk();

/*
 * All process call this function at the beginning to establish communication between them and the clock module.
 * Again, remember that the clock is only emulation!
 */
void initClk();

/*
 * All process call this function at the end to release the communication
 * resources between them and the clock module.
 * Again, Remember that the clock is only emulation!
 * Input: terminateAll: a flag to indicate whether that this is the end of simulation.
 *                      It terminates the whole system and releases resources.
 */

void destroyClk(bool terminateAll);

/// @brief Struct to hold the process information read from the input file
struct process
{
    int id;
    int arrival_time;
    int run_time;
    int priority;
    int base;
    int limit;
};

/// @brief Struct for messages sent to the scheduler, containing the process information
struct schedMsgbuff
{
    long mtype;
    struct process mprocess;
};

struct memReqMsgbuff {
        long mtype;
        struct {
            int process_id;
            int address;
            char op;
            int time;
        } mrequest;
    };


/// @brief Gets the ID of the existing message queue for the scheduler to receive process information upon process arrival
/// @param msgid Pointer to store the ID of the existing message queue
/// @param mq_key The key to use for retrieving the message queue.
/// @return Status of the message queue retrieval (0 for success, -1 for failure)
int get_message_queue(int *msgid, int mq_key);



union Semun
{
    int val;
};

/// @brief Creates a semaphore for synchronizing access to shared resources between the scheduler and the processes.
/// @param semid Semaphore ID to store the created semaphore's ID.
/// @param sem_size Number of semaphores in the set.
/// @return Status of the semaphore creation. (0 for success, -1 for failure)
int create_semaphore(int *semid, int sem_size);

/// @brief Gets the ID of the existing semaphore for synchronizing access to the remaining time shared memory segment, allowing the scheduler and processes to coordinate access to it
/// @param semid Pointer to store the ID of the existing semaphore
/// @param semkey The key to use for retrieving the semaphore.
/// @return Status of the semaphore retrieval (0 for success, -1 for failure)
int get_semaphore(int *semid, int semkey);

/// @brief Decrements the specified semaphore by 1, blocking if the semaphore value is 0 or less
/// @param semid semaphore set ID
/// @param sem_num semaphore number in the set
/// @return Status of the semaphore operation (0 for success, -1 for failure)
int down(int semid, int sem_num);

/// @brief Increments the specified semaphore by 1
/// @param semid semaphore set ID
/// @param sem_num semaphore number in the set
/// @return Status of the semaphore operation (0 for success, -1 for failure)
int up(int semid, int sem_num);

#endif
