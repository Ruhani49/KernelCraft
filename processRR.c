#include "headers.h"

#define MAX_REQUEST_LINE 256

typedef struct
{
    int time;
    int address;
    char op; /* 'r' or 'w' */
} MemoryRequest;

int remainingtime;
int proc_start;

static void preempt(void)
{
    printf("[process.c]: Received SIGUSR1, preempted at time: %d with remaining time: %d\n", getClk(), remainingtime);
    pause();
}

static void cont(void)
{
    proc_start = getClk();
    printf("[process.c]: Received SIGCONT, resuming execution at time: %d with remaining time: %d\n", getClk(), remainingtime);
}

static int countRequestsInFile(FILE *file)
{
    int count = 0;
    char line[MAX_REQUEST_LINE];

    while (fgets(line, sizeof(line), file))
    {
        char *p = line;
        while (*p == ' ' || *p == '\t')
            p++;

        if (*p == '#' || *p == '\n' || *p == '\0')
            continue;

        count++;
    }

    rewind(file);
    return count;
}

static int loadRequestsIntoArray(FILE *file, MemoryRequest requests[], int requestCount)
{
    char line[MAX_REQUEST_LINE];
    int index = 0;

    while (fgets(line, sizeof(line), file) && index < requestCount)
    {
        char *p = line;
        while (*p == ' ' || *p == '\t')
            p++;

        if (*p == '#' || *p == '\n' || *p == '\0')
            continue;

        char addressStr[65];

        if (sscanf(p, "%d %64s %c", &requests[index].time, addressStr, &requests[index].op) == 3)
        {
            requests[index].address = (int)strtol(addressStr, NULL, 2);
            index++;
        }
    }

    return index;
}

static void handleDueRequests(const MemoryRequest requests[], int requestCount, int *nextRequest, int elapsedTime)
{
    while (*nextRequest < requestCount && requests[*nextRequest].time <= elapsedTime)
    {
        printf("[process.c]: Request due at time %d -> address=%d, op=%c\n",
               requests[*nextRequest].time,
               requests[*nextRequest].address,
               requests[*nextRequest].op);
        (*nextRequest)++;
        // TODO notify scheduler of memory request via IPC (e.g. message queue)
    }
}

int main(int argc, char *argv[])
{
    if (argc < 4)
    {
        fprintf(stderr, "Usage: %s <remaining_time> <semid> <id>\n", argv[0]);
        return 1;
    }

    int semid = atoi(argv[2]);
    const char *processId = argv[3];

    char filename[128];
    snprintf(filename, sizeof(filename), "requests_%s.txt", processId);

    FILE *file = fopen(filename, "r");
    if (!file)
    {
        perror("fopen requests file");
        return 1;
    }

    int requestCount = countRequestsInFile(file);

    down(semid, 0);
    initClk();

    signal(SIGUSR1, preempt);
    signal(SIGCONT, cont);

    remainingtime = atoi(argv[1]);
    proc_start = getClk();

    int nextRequest = 0;
    int time_elapsed = 0;

    if (requestCount > 0)
    {
        MemoryRequest requests[requestCount];
        loadRequestsIntoArray(file, requests, requestCount);

        while (remainingtime > 0)
        {
            if (getClk() - proc_start >= 1)
            {
                time_elapsed++;
                remainingtime--;
                proc_start = getClk();
                handleDueRequests(requests, requestCount, &nextRequest, time_elapsed);
            }
        }
    }
    else
    {
        while (remainingtime > 0)
        {
            if (getClk() - proc_start >= 1)
            {
                time_elapsed++;
                remainingtime--;
                proc_start = getClk();
            }
        }
    }

    fclose(file);

    printf("[process.c]: Process finished execution, at time: %d\n", getClk());
    destroyClk(false);
    semctl(semid, 0, IPC_RMID);

    exit(0);
}