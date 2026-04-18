#include "scheduler.h"
#include "queue.h"
#include <math.h> 


bool generator_done = false;
Queue cpu_queue;
PCB *currentProcess = NULL;
int msgq_id = -1;
int remainingTime = 0;


HashTable pcb_table;
PerfMetrics global_metrics;



// TwoCPU: signal handler and TwoCPU() share this state
static bool twocpu_active = false;
static int twocpu_switch_overhead = 0;

int main(int argc, char *argv[])
{

    signal(SIGCHLD, processFinished);
    signal(SIGUSR2, endInput);
    signal(SIGUSR1, SIG_IGN);
    
    FILE *log = fopen(LOG_FILE, "w");
    if (log)
    {
        fprintf(log, "#At time x process y state arr w total z remain y wait k\n");
        fclose(log);
    }
    if (argc > 1)
    {
           initPerfMetrics(&global_metrics);
        int status = get_scheduler_queue(&msgq_id);
        if (status == -1)
        {
            exit(2);
        }
        
        char *algorithm = argv[1];
        if (!strcmp(algorithm, "1"))
        {
            HPF();
            
        }
        else if (!strcmp(algorithm, "2"))
        {
            int quantum_arg = 1;
            if (argc > 2 && argv[2] != NULL)
                quantum_arg = atoi(argv[2]);

            if (quantum_arg < 1)
                quantum_arg = 1;
            RR(quantum_arg);
        }
        else if (!strcmp(algorithm, "3"))
        {
            int N = atoi(argv[3]);
            int M = atoi(argv[4]);
            TwoCPU(N, M);
        }
        else
        {
            printf("Invalid algorithm\n");
        }
    }
    else
    {
        printf("invalid input\n");
    }
    destroyClk(true);
}


void cleanUp()
{
    printf("[scheduler.c]: Cleaning up scheduler resources...\n");
    if (currentProcess)
    {
        kill(currentProcess->pid, SIGKILL);
        free(currentProcess);
    }
    hash_table_destroy(&pcb_table);
    while (!isEmpty(&cpu_queue))
    {
        PCB *pcb = dequeue(&cpu_queue);
        if (pcb->pid > 0)
        {
            kill(pcb->pid, SIGKILL);
        }
        free(pcb);
    }
    destroyClk(true);
}


int create_semaphore(int *semid)
{
    *semid = semget(SEMKEY, 1, 0666 | IPC_CREAT);
    if (*semid == -1)
    {
        return -1;
    }
    union Semun semun;
    semun.val = 0;
    if (semctl(*semid, 0, SETVAL, semun) == -1)
    {
        return -1;
    }
    return 0;
}

void interruptHandler()
{
    printf("[scheduler.c]: Received SIGINT, cleaning up and terminating scheduler...\n");
    cleanUp();
    exit(0);
}

void wait_next_clock_tick()
{
    static int t;
    t = getClk();
    
    while (getClk() == t)
        ;
}

void sync_pcb_wait(PCB *pcb)
{
    if (!pcb)
        return;
    pcb->waitTime = getClk() - pcb->arrival - (pcb->runTime - pcb->remainingTime);
    if (pcb->waitTime < 0)
        pcb->waitTime = 0;
}

void executeProcess(PCB *block)
{

    int pid = fork();
    if (pid == -1)
    {
        perror("fork");
        free(block);
        exit(1);
    }

    if (pid == 0)
    {
        char remainingTime[16];
        snprintf(remainingTime, sizeof(remainingTime), "%d", block->remainingTime);
        execl("./process.out", "./process.out", remainingTime, (char *)NULL);
        perror("execl process.out");
        exit(1);
    }
    block->pid = pid;
}

PCB* enqueuePCB(Queue *queue, struct schedMsgbuff message, bool byPriority)
{
    struct process process = message.mprocess;
    PCB *block = (PCB *)malloc(sizeof(PCB));

    if (!block)
    {
        perror("malloc PCB");
        return NULL;
    }

    block->startTime = -1;
    block->remainingTime = process.run_time;
    block->runTime = process.run_time;
    block->waitTime = 0;
    block->state = WAITING;
    block->arrival = process.arrival_time;
    block->id = process.id;
    block->priority = process.priority;
    block->pid = -1;
    if (byPriority)
    {
        enqueueByPriority(queue, block, process.priority);
    }else{
        enqueue(queue, block);
    }
    return block;
}

void dequeuePCB(Queue *queue, PCB** currentProcess)
{
    *currentProcess = peek(queue);
    if (*currentProcess)
    {
        if ((*currentProcess)->startTime == -1)
        {
            (*currentProcess)->startTime = getClk();
            sync_pcb_wait(*currentProcess);
            executeProcess(*currentProcess);
            hash_table_insert(&pcb_table, *currentProcess);
            logProcess(*currentProcess, STARTED, 0, 0);
            printf("[scheduler.c]: Process %d started at time %d\n", (*currentProcess)->id, getClk());
        }
        else
        {
            sync_pcb_wait(*currentProcess);
            printf("[scheduler.c]: Process with ID %d PID %d resumed at time %d with remaining time %d\n", (*currentProcess)->id, (*currentProcess)->pid, getClk(), (*currentProcess)->remainingTime);
            if(kill((*currentProcess)->pid, SIGCONT) == -1)
            {
                perror("kill SIGCONT in dequeuePCB");
            }
            logProcess(*currentProcess, RESUMED, 0, 0);
        }
        remainingTime = (*currentProcess)->remainingTime;

        dequeue(queue);
        (*currentProcess)->state = RUNNING;
    }
}

void processFinished()
{
    int status;
    int finished_pid = wait(NULL);
    if (finished_pid == -1)
    {
        perror("[scheduler.c]: wait failed in processFinished");
        cleanUp();
        exit(1);
    }
    
    PCB *finishedProcess = hash_table_search(&pcb_table, finished_pid);
    if(finishedProcess == NULL)
    {
        printf("[scheduler.c]: Warning: finished process with pid %d not found in PCB table\n", finished_pid);
        return;
    }
    printf("[scheduler.c]: Received SIGCHLD, process %d finished at time %d\n", finishedProcess ? finishedProcess->id : -1, getClk());
    int finishTime = getClk();
    finishedProcess->remainingTime = 0;
    sync_pcb_wait(finishedProcess);
    int TA = finishTime - finishedProcess->arrival;
    float WTA = (float)TA / finishedProcess->runTime;
    finishedProcess->state = FINISHED;
    addProcessMetrics(&global_metrics, finishedProcess->runTime, finishedProcess->waitTime, WTA);
    logProcess(finishedProcess, FINISHED, TA, WTA);
    printf("[scheduler.c]: Process %d finished at time %d\n", finishedProcess->id, finishTime);
    hash_table_delete(&pcb_table, finishedProcess->pid);
    free(currentProcess);

    if (rr_active)
    {
        rr_quantum_remaining = 0;
        rr_switch_overhead = SWITCH_OVERHEAD;
        return;
    }
    
    wait_next_clock_tick();
}

const char *stateToString(int state)
{
    switch (state)
    {
    case STARTED:
        return "started";
    case RESUMED:
        return "resumed";
    case STOPPED:
        return "stopped";
    case FINISHED:
        return "finished";
    default:
        return "unknown";
    }
}

int create_process_queue(int key)
{
    int msgid = msgget(key, 0666 | IPC_CREAT);
    if (msgid == -1)
    {
        perror("msgget failed");
        // TODO Clean up any other resources if needed
        destroyClk(true);
        exit(1);
    }
    return msgid;
}

void logProcess(const PCB *pcb, int logState, int TA, float WTA)
{
    if (!pcb)
    {
        return;
    }

    FILE *myFile = fopen(LOG_FILE, "a");
    if (!myFile)
    {
        perror("fopen scheduler.log");
        return;
    }

    fprintf(myFile,
            "At time %d process %d state %s arr %d total %d remain %d wait %d",
            getClk(), pcb->id, stateToString(logState), pcb->arrival,
            pcb->runTime, pcb->remainingTime, pcb->waitTime);

    if (logState == FINISHED)
    {
        fprintf(myFile, " TA %d WTA %.2f", TA, WTA);
    }

    fprintf(myFile, "\n");
    fclose(myFile);
}

void endInput()
{
    generator_done = true;
}

void initPerfMetrics(PerfMetrics *metrics) {
    if (!metrics) return;
    metrics->total_processes = 0;
    metrics->total_useful_time = 0;
    metrics->total_waiting_time = 0;
    metrics->total_wta = 0.0f;
    metrics->wtas_capacity = 100; // start with capacity for 100 processes
    metrics->wtas = (float *)malloc(metrics->wtas_capacity * sizeof(float));
}

void addProcessMetrics(PerfMetrics *metrics, int runTime, int waitTime, float wta) {
    if (!metrics) return;
    
    // Resize array if we have more processes than expected
    if (metrics->total_processes >= metrics->wtas_capacity) {
        metrics->wtas_capacity *= 2;
        metrics->wtas = (float *)realloc(metrics->wtas, metrics->wtas_capacity * sizeof(float));
    }
    
    metrics->wtas[metrics->total_processes] = wta;
    metrics->total_processes++;
    
    metrics->total_useful_time += runTime;
    metrics->total_waiting_time += waitTime;
    metrics->total_wta += wta;
}

void generatePerfFile(const char *filename, const PerfMetrics *metrics, int total_elapsed_time) {
    FILE *f = fopen(filename, "w");
    if (!f) {
        perror("Error opening .perf file");
        return;
    }

    if (metrics->total_processes == 0 || total_elapsed_time <= 0) {
        fprintf(f, "CPU utilization = 0.00%%\n");
        fprintf(f, "Avg WTA = 0.00\n");
        fprintf(f, "Avg Waiting = 0.00\n");
        fprintf(f, "Std WTA = 0.00\n");
        fclose(f);
        return;
    }

    // Calculations based exactly on FAQ formulas
    float cpu_utilization = ((float)metrics->total_useful_time / (float)total_elapsed_time) * 100.0f;
    float avg_wta = metrics->total_wta / (float)metrics->total_processes;
    float avg_waiting = (float)metrics->total_waiting_time / (float)metrics->total_processes;

    // Variance & Standard Deviation calculation
    float variance_sum = 0.0f;
    for (int i = 0; i < metrics->total_processes; i++) {
        float diff = metrics->wtas[i] - avg_wta;
        variance_sum += (diff * diff);
    }
    float std_wta = sqrt(variance_sum / (float)metrics->total_processes);

    // Write correctly formatted results
    fprintf(f, "CPU utilization = %.2f%%\n", cpu_utilization);
    fprintf(f, "Avg WTA = %.2f\n", avg_wta);
    fprintf(f, "Avg Waiting = %.2f\n", avg_waiting);
    fprintf(f, "Std WTA = %.2f\n", std_wta);

    fclose(f);
}

void freePerfMetrics(PerfMetrics *metrics) {
    if (metrics && metrics->wtas) {
        free(metrics->wtas);
        metrics->wtas = NULL;
    }
}