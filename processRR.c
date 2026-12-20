#include "headers.h"
#include <errno.h>

#define MAX_REQUEST_LINE 256

static char *skipHiddenPrefix(char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;

    while ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF)
        p += 3;

    while ((unsigned char)p[0] == 0xE2 && (unsigned char)p[1] == 0x80 && (unsigned char)p[2] == 0x8B)
        p += 3;

    return p;
}

typedef struct
{
    int time;
    int address;
    char op; /* 'r' or 'w' */
} MemoryRequest;

int remainingtime;
int time_elapsed;
int proc_start;
int mem_req_msgq_id = -1;
int semid = -1;
int process_id = -1;
volatile sig_atomic_t memory_response_received = 0;
static void preempt()
{
    printf("[process.c]: Received SIGUSR1, preempted at time: %d with remaining time: %d\n", getClk(), remainingtime);
    // pause();
}

static void cont()
{
    proc_start = getClk();
    memory_response_received = 1;

    printf("[process.c]: Process %d received SIGCONT, resuming execution at time: %d with remaining time: %d\n",
           process_id, getClk(), remainingtime);
}

static int countRequestsInFile(FILE *file)
{
    int count = 0;
    char line[MAX_REQUEST_LINE];

    while (fgets(line, sizeof(line), file))
    {
        char *p = skipHiddenPrefix(line);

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
        char *p = skipHiddenPrefix(line);

        if (*p == '#' || *p == '\n' || *p == '\0')
            continue;

        char addressStr[65];

        if (sscanf(p, "%d %64s %c", &requests[index].time, addressStr, &requests[index].op) == 3)
        {
            requests[index].address = (int)strtol(addressStr, NULL, 16);
            printf("[process.c]: Loaded memory request: time=%d, address=0x%X, op=%c\n", requests[index].time, requests[index].address, requests[index].op);
            index++;
        }
    }
    fclose(file);
    return index;
}

static int sendMemoryRequest(int mem_req_msgq_id, int process_id, int address, char op, int time)
{
    
     struct memReqMsgbuff message;
    message.mtype = process_id;
    message.mrequest.process_id = process_id;
    message.mrequest.address = address;
    message.mrequest.op = op;
    message.mrequest.time = time;

    memory_response_received = 0;

    if (msgsnd(mem_req_msgq_id, &message, sizeof(message.mrequest), 0) == -1)
    {
        perror("msgsnd memory request");
        return -1;
    }

    printf("[process.c]: Waiting for memory request response for process %d at time %d\n",
           process_id, getClk());

    remainingtime--;
    time_elapsed++;

    while (!memory_response_received)
    {
        // Wait until the scheduler sends SIGCONT.
    }

    proc_start = getClk();
    return 0;
}



static void handleDueRequests(const MemoryRequest requests[], int requestCount, int *nextRequest, int mem_req_msgq_id, int process_id)
{
    while (*nextRequest < requestCount && requests[*nextRequest].time <= time_elapsed)
    {
        
        sendMemoryRequest(mem_req_msgq_id, process_id, requests[*nextRequest].address, requests[*nextRequest].op, requests[*nextRequest].time);
        (*nextRequest)++;
    }
}

int main(int argc, char *argv[])
{
    if (argc < 4)
    {
        fprintf(stderr, "Usage: %s <remaining_time> <semid> <id>\n", argv[0]);
        return 1;
    }

    semid = atoi(argv[2]);
    const char *processId = argv[3];
    process_id = atoi(argv[3]);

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
    semctl(semid, 0, IPC_RMID);
    get_message_queue(&mem_req_msgq_id, MEMREQ_MQ_KEY);
    signal(SIGUSR1, preempt);
    signal(SIGCONT, cont);

    remainingtime = atoi(argv[1]);
    proc_start = getClk();

    int nextRequest = 0;
    time_elapsed = 0;

    
    MemoryRequest requests[requestCount];
    loadRequestsIntoArray(file, requests, requestCount);
    handleDueRequests(requests, requestCount, &nextRequest, mem_req_msgq_id, process_id);
    while (remainingtime > 0)
    {
        if (getClk() - proc_start >= 1)
        {
            time_elapsed++;
            remainingtime--;
            proc_start = getClk();
            printf("[process.c]: Time elapsed for process %d: %d, remaining time: %d\n", process_id, time_elapsed, remainingtime);
            handleDueRequests(requests, requestCount, &nextRequest, mem_req_msgq_id, process_id);
        }
    }
    

    

    printf("[process.c]: Process finished execution, at time: %d\n", getClk());
    destroyClk(false);
    

    exit(0);
}