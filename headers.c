#include "headers.h"

int *shmaddr;

int getClk()
{
    return *shmaddr;
}

void initClk()
{
    int shmid = shmget(SHKEY, 4, 0444);
    while ((int)shmid == -1)
    {
        // Make sure that the clock exists
        printf("Wait! The clock not initialized yet!\n");
        sleep(1);
        shmid = shmget(SHKEY, 4, 0444);
    }
    shmaddr = (int *)shmat(shmid, (void *)0, 0);
}

void destroyClk(bool terminateAll)
{
    shmdt(shmaddr);
    if (terminateAll)
    {
        killpg(getpgrp(), SIGINT);
    }
}

int get_message_queue(int *msgid, int mq_key)
{
    *msgid = msgget(mq_key, 0444);
    if (*msgid == -1)
    {
        perror("msgget failed");
        return -1;
    }
    return 0;
}



int create_semaphore(int *semid)
{
    *semid = semget(IPC_PRIVATE, 1, 0666 | IPC_CREAT);
    if (*semid == -1)
    {
        perror("Error in create_semaphore()");
        return -1;
    }
    union Semun semun;
    semun.val = 0;
    if (semctl(*semid, 0, SETVAL, semun) == -1)
    {
        perror("Error in create_semaphore() - semctl SETVAL");
        return -1;
    }
    return 0;
}

int get_semaphore(int *semid, int semkey)
{
    *semid = semget(semkey, 1, 0444);
    if (*semid == -1)
    {
        perror("Error in get_semaphore()");
        return -1;
    }
    return 0;
}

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
