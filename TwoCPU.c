#include "scheduler.h"
#include <sys/shm.h>
#include <sys/msg.h>
#include <math.h>

// --- Inter-Process Communication & Shared Memory Structures ---

struct shm_stats
{
    int count[2];
    int total_time[2];
};

struct cpu_msgbuf
{
    long mtype;
    struct schedMsgbuff data;
    int command; // 0 = PROCESS, 1 = STEAL_REQ, 2 = APPLY_OVERHEAD, 3 = STEAL_FAIL, 4 = ENQUEUE_ACK
};

// Global variables for parent scheduler
static int msgq_cpu1;
static int msgq_cpu2;
static int msgq_feedback;
static int shmid;
static struct shm_stats *stats;
static pid_t pid1 = -1;
static pid_t pid2 = -1;
static PerfMetrics child_metrics;

// Global variables for child processes to use in signal handlers
static int local_cpu_id = -1;
static char local_log_file[32];
static int child_switch_overhead = 0;
static int child_steal_overhead = 0;
static int twocpu_batch_ready = 0;
static int twocpu_batch_tick = -1;

void cleanUpTwoCPU();
void endInputTwoCPU();
void cleanUpChild();
void generatorBatchReady(int signum);

void generatorBatchReady(int signum)
{
    (void)signum;
    twocpu_batch_ready = 1;
    twocpu_batch_tick = getClk();
}

// Custom logger to support scheduler_1.log and scheduler_2.log
void logProcessTwoCPU(const PCB *pcb, int logState, int TA, float WTA, int cpu_id)
{
    if (!pcb)
        return;
    char filename[32];
    snprintf(filename, sizeof(filename), "scheduler_%d.log", cpu_id);

    FILE *myFile = fopen(filename, "a");
    if (!myFile)
    {
        perror("fopen cpu log");
        return;
    }

    if (logState == STOLEN)
    {
        fprintf(myFile,
                "At time %d process %d was stolen",
                getClk(), pcb->id);
    }
    else
    {
        fprintf(myFile,
                "At time %d process %d state %s arr %d total %d remain %d wait %d",
                getClk(), pcb->id, stateToString(logState), pcb->arrival,
                pcb->runTime, pcb->remainingTime, pcb->waitTime);

        if (logState == FINISHED)
        {
            fprintf(myFile, " TA %d WTA %.2f", TA, WTA);
        }
    }
    fprintf(myFile, "\n");
    fclose(myFile);
}

// Child SIGCHLD Handler
void child_processFinished(int signum)
{
    int status;
    int finished_pid = waitpid(-1, &status, WNOHANG);
    if (finished_pid <= 0)
        return;

    PCB *finishedProcess = hash_table_search(&pcb_table, finished_pid);
    if (finishedProcess == NULL)
    {
        printf("[CPU %d]: Warning: Finished process with PID %d not found in hash table\n", local_cpu_id, finished_pid);
        return;
    }

    int finishTime = getClk();
    finishedProcess->remainingTime = 0;
    sync_pcb_wait(finishedProcess);

    int TA = finishTime - finishedProcess->arrival;
    float WTA = (float)TA / finishedProcess->runTime;
    finishedProcess->state = FINISHED;
    addProcessMetrics(&child_metrics, finishedProcess->runTime, finishedProcess->waitTime, WTA);
    logProcessTwoCPU(finishedProcess, FINISHED, TA, WTA, local_cpu_id);
    printf("[CPU %d]: Received SIGCHLD from process %d at time %d\n", local_cpu_id, finishedProcess->id, finishTime);

    hash_table_delete(&pcb_table, finishedProcess->pid);
    free(currentProcess);
    currentProcess = NULL;
    remainingTime = 0;

    child_switch_overhead = SWITCH_OVERHEAD;
}

// --- Child FCFS Scheduler Function ---
void child_scheduler(int cpu_id, int msgq_in, int msgq_feedback, struct shm_stats *stats)
{
    local_cpu_id = cpu_id;
    char local_perf_file[32];
    initPerfMetrics(&child_metrics);
    snprintf(local_log_file, sizeof(local_log_file), "scheduler_%d.log", cpu_id);
    snprintf(local_perf_file, sizeof(local_perf_file), "scheduler_%d.perf", cpu_id);
    // Create new log file header
    FILE *log = fopen(local_log_file, "w");
    if (log)
    {
        fprintf(log, "#At time x process y state arr w total z remain y wait k\n");
        fclose(log);
    }
    initializeQueue(&cpu_queue);
    initialize_hash_table(&pcb_table, HASH_TABLE_SIZE);
    signal(SIGCHLD, child_processFinished);
    signal(SIGINT, cleanUpChild);

    struct cpu_msgbuf msg;
    int last_clock_tick = 0;
    bool logged_end = false;
    bool paused = false;

    while (1)
    {
        if (generator_done && hash_table_get_count(&pcb_table) == 0 && queueSize(&cpu_queue) == 0 && !currentProcess)
        {
            printf("[CPU %d]: No more processes, exiting...\n", cpu_id);
            generatePerfFile(local_perf_file, &child_metrics, getClk());
            break;
        }
        else if (generator_done && !logged_end)
        {
            printf("[CPU %d]: Generator done, waiting for remaining processes to finish...\n", cpu_id);
            logged_end = true;
        }

        while (msgrcv(msgq_in, &msg, sizeof(msg) - sizeof(long), 0, IPC_NOWAIT | MSG_NOERROR) != -1)
        {

            if (msg.command == 0)
            {
                // New Process Received
                printf("[CPU %d]: Received process %d at time %d\n", cpu_id, msg.data.mprocess.id, getClk());
                PCB *block = enqueuePCB(&cpu_queue, msg.data, 0);

                struct cpu_msgbuf ack;
                ack.mtype = 2;
                ack.command = 4;
                msgsnd(msgq_feedback, &ack, sizeof(ack) - sizeof(long), 0);
            }
            else if (msg.command == 1)
            {
                // Steal Request
                PCB *stolen = dequeueBack(&cpu_queue);
                struct cpu_msgbuf reply;
                reply.mtype = 1;
                printf("[CPU %d]: Preparing reply for steal request at time %d\n", cpu_id, getClk());
                if (stolen)
                {
                    reply.data.mprocess.id = stolen->id;
                    reply.data.mprocess.arrival_time = stolen->arrival;
                    reply.data.mprocess.run_time = stolen->runTime;
                    reply.data.mprocess.priority = stolen->priority;
                    reply.command = 0; // Success

                    if (stolen->pid > 0)
                    {
                        hash_table_delete(&pcb_table, stolen->pid);
                        kill(stolen->pid, SIGKILL);
                        semctl(stolen->semId, 0, IPC_RMID);
                    }
                    logProcessTwoCPU(stolen, STOLEN, 0, 0, cpu_id);
                    free(stolen);
                }
                else
                {
                    printf("[CPU %d]: Error: No process to steal at time %d\n", cpu_id, getClk());
                    reply.command = 3;
                    exit(1);
                }
                printf("[CPU %d]: Sending reply at time %d\n", cpu_id, getClk());
                msgsnd(msgq_feedback, &reply, sizeof(reply) - sizeof(long), 0);
            }
            else if (msg.command == 2)
            {
                printf("[CPU %d]: Received steal overhead command at time %d\n", cpu_id, getClk());
                child_steal_overhead += STEAL_OVERHEAD;

                if (remainingTime > 0 && currentProcess && !paused)
                {
                    if (getClk() - last_clock_tick >= 1)
                    {
                        last_clock_tick = getClk();
                        remainingTime--;
                    }
                    kill(currentProcess->pid, SIGUSR1);
                    paused = true;
                }
            }
        }

        int current_rem = currentProcess ? remainingTime : 0;
        stats->count[cpu_id - 1] = queueSize(&cpu_queue);
        stats->total_time[cpu_id - 1] = totalRemainingTime(&cpu_queue) + current_rem;

        if (!currentProcess && !isEmpty(&cpu_queue) && child_steal_overhead == 0 && child_switch_overhead == 0)
        {
            currentProcess = dequeue(&cpu_queue);
            sync_pcb_wait(currentProcess);
            currentProcess->startTime = getClk();
            up(currentProcess->semId, 0);
            remainingTime = currentProcess->runTime;
            printf("[CPU %d]: Process %d started at time %d\n", cpu_id, currentProcess->id, getClk());

            if (currentProcess->pid > 0)
            {
                logProcessTwoCPU(currentProcess, STARTED, 0, 0, cpu_id);
            }
            currentProcess->state = RUNNING;
        }

        if (getClk() - last_clock_tick >= 1)
        {
            last_clock_tick = getClk();

            // Handle steal/switch overhead without blocking the while-loop
            if (child_steal_overhead > 0)
            {
                child_steal_overhead--;
                printf("[CPU %d]: In steal overhead, %d seconds remaining at time %d\n", cpu_id, child_steal_overhead, getClk());
                if (child_steal_overhead == 0)
                {
                    printf("[CPU %d]: Steal overhead finished at time %d\n", cpu_id, getClk());
                    if (currentProcess)
                    {
                        kill(currentProcess->pid, SIGCONT);
                        paused = false;
                    }
                }

                continue;
            }
            if (child_switch_overhead > 0)
            {
                child_switch_overhead--;
                continue;
            }

            if (currentProcess)
            {
                if (remainingTime > 0)
                {
                    remainingTime--;
                }
            }
        }
    }
    cleanUpChild();
}

// --- Main Parent Scheduler Function ---
void TwoCPU(int N, int M)
{

    initClk();

    // Initialize IPC
    msgq_cpu1 = msgget(MQ1KEY, 0666 | IPC_CREAT);
    msgq_cpu2 = msgget(MQ2KEY, 0666 | IPC_CREAT);
    msgq_feedback = msgget(MQ3KEY, 0666 | IPC_CREAT);
    shmid = shmget(SH2KEY, sizeof(struct shm_stats), IPC_CREAT | 0666);
    stats = (struct shm_stats *)shmat(shmid, NULL, 0);
    stats->count[0] = 0;
    stats->count[1] = 0;
    stats->total_time[0] = 0;
    stats->total_time[1] = 0;

    // Fork CPU Schedulers
    pid1 = fork();
    if (pid1 == 0)
    {
        child_scheduler(1, msgq_cpu1, msgq_feedback, stats);
    }
    else if (pid1 < 0)
    {
        perror("Failed to fork CPU 1");
        cleanUpTwoCPU();
        exit(1);
    }

    pid2 = fork();
    if (pid2 == 0)
    {
        child_scheduler(2, msgq_cpu2, msgq_feedback, stats);
    }
    else if (pid2 < 0)
    {
        perror("Failed to fork CPU 2");
        cleanUpTwoCPU();
        exit(1);
    }
    signal(SIGUSR2, endInputTwoCPU);
    signal(SIGUSR1, generatorBatchReady);
    signal(SIGINT, cleanUpTwoCPU);
    signal(SIGCHLD, SIG_IGN); // Parent doesn't need to handle child signals

    struct schedMsgbuff message;
    int last_steal_check = 0;
    int logged_end = false;
    int local_counts[2] = {0, 0};
    int local_times[2] = {0, 0};
    int pending_enqueue_acks = 0;
    bool Stolen = false;
    int lastStolen = 0;
    int steal_cooldown_until = 0;
    // Parent Loop: Distribute and Steal
    while (1)
    {
        // Drain enqueue acknowledgements from children.
        struct cpu_msgbuf ack_msg;
        while (msgrcv(msgq_feedback, &ack_msg, sizeof(ack_msg) - sizeof(long), 2, IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            if (ack_msg.command == 4 && pending_enqueue_acks > 0)
                pending_enqueue_acks--;
        }

        if (generator_done && stats->count[0] == 0 && stats->count[1] == 0 && pending_enqueue_acks == 0)
        {
            printf("[Parent]: All processes finished and acknowledged, waiting for children to finish...\n");
            waitpid(pid1, NULL, 0);
            waitpid(pid2, NULL, 0);
            break;
        }
        else if (generator_done && !logged_end)
        {
            printf("[scheduler.c]: Generator done, waiting for children to finish...\n");
            logged_end = true;
        }

        // 2. Receive from Generator and Assign to child
        while (!generator_done && msgrcv(msgq_id, &message, sizeof(message.mprocess), 1, IPC_NOWAIT | MSG_NOERROR) != -1)
        {
            int target_cpu_idx = 0;

            if (local_counts[1] < local_counts[0])
            {
                target_cpu_idx = 1;
            }

            struct cpu_msgbuf send_msg;
            send_msg.mtype = 1;
            send_msg.data = message;
            send_msg.command = 0; // New Process

            int target_q = (target_cpu_idx == 0) ? msgq_cpu1 : msgq_cpu2;
            msgsnd(target_q, &send_msg, sizeof(send_msg) - sizeof(long), 0);
            printf("[Parent]: Sent process %d to CPU %d at time %d\n", message.mprocess.id, target_cpu_idx + 1, getClk());
            // Increment estimated count locally to prevent all simultaneous processes going to the same CPU
            local_counts[target_cpu_idx]++;
            pending_enqueue_acks++;
        }

        // 3. Stealing Mechanism (Every N cycles)
        // Wait for batch to be ready (generator finished sending all processes at this tick)
        // Then check every N seconds, or if we just finished a steal overhead (3 seconds), re-check immediately
        if (((twocpu_batch_ready && twocpu_batch_tick == getClk()) || generator_done) &&
    getClk() > 0 &&
    (getClk() - last_steal_check >= N && getClk() >= steal_cooldown_until))
        {

            // Do not steal until children explicitly acknowledge enqueue completion.
            printf("[Parent]: Checking steal conditions at time %d\n", getClk());
            if (pending_enqueue_acks > 0)
            {
                printf("[Parent]: Waiting for pending enqueue acknowledgements before stealing at time %d\n", getClk());
                continue;
            }
            printf("[Parent]: Checking for steal opportunities at time %d\n", getClk());
            local_counts[0] = stats->count[0];
            local_counts[1] = stats->count[1];
            local_times[0] = stats->total_time[0];
            local_times[1] = stats->total_time[1];

            // Reset Stolen flag only after we've checked following the overhead period
            // if (Stolen && getClk() - lastStolen >= 3)
            // {
            //     Stolen = false;
            // }

            last_steal_check = getClk();
            if (abs(local_times[0] - local_times[1]) > M)
            {
                printf("[Parent]: Time difference %d exceeds threshold %d at time %d, initiating steal...\n", abs(local_times[0] - local_times[1]), M, getClk());
                int richer_idx = (local_times[0] > local_times[1]) ? 0 : 1;
                int poorer_idx = 1 - richer_idx;

                if (stats->count[richer_idx] < 1)
                {
                    printf("[Parent]: No processes to steal from CPU %d, aborting steal attempt at time %d\n", richer_idx + 1, getClk());
                }
                else
                {
                    int richer_q = (richer_idx == 0) ? msgq_cpu1 : msgq_cpu2;
                    int poorer_q = (poorer_idx == 0) ? msgq_cpu1 : msgq_cpu2;

                    // Send Steal Request to Richer CPU
                    struct cpu_msgbuf cmd_msg;
                    cmd_msg.mtype = 1;
                    cmd_msg.command = 1;
                    printf("[Parent]: Requesting a steal from CPU %d to CPU %d\n", richer_idx + 1, poorer_idx + 1);
                    msgsnd(richer_q, &cmd_msg, sizeof(cmd_msg) - sizeof(long), 0);

                    // Wait for Stolen Process on Feedback Queue
                    struct cpu_msgbuf stolen_msg;
                    printf("[Parent]: Waiting for stolen process from CPU %d\n", richer_idx + 1);
                    if (msgrcv(msgq_feedback, &stolen_msg, sizeof(stolen_msg) - sizeof(long), 1, MSG_NOERROR) != -1)
                    {
                        if (stolen_msg.command != 0)
                        {
                            printf("[Parent]: CPU %d could not provide a process to steal at time %d\n", richer_idx + 1, getClk());
                        }
                        else
                        {

                            // Send to Poorer CPU
                            printf("[Parent]: Sending stolen process %d to CPU %d\n", stolen_msg.data.mprocess.id, poorer_idx + 1);
                            stolen_msg.command = 0;
                            msgsnd(poorer_q, &stolen_msg, sizeof(stolen_msg) - sizeof(long), 0);

                            // Apply 3 second overhead to BOTH CPUs
                            cmd_msg.command = 2; // Overhead
                            msgsnd(msgq_cpu1, &cmd_msg, sizeof(cmd_msg) - sizeof(long), 0);
                            msgsnd(msgq_cpu2, &cmd_msg, sizeof(cmd_msg) - sizeof(long), 0);
                            printf("[Parent]: Applied steal overhead to both CPUs\n");
                            local_times[richer_idx] -= stolen_msg.data.mprocess.run_time;
                            local_times[poorer_idx] += stolen_msg.data.mprocess.run_time;
                        }
                    }

                    twocpu_batch_ready = 0;
                    twocpu_batch_tick = -1;

                    // lastStolen = getClk();
                    // Stolen = true;
                    lastStolen = getClk();
                    Stolen = true;
                   steal_cooldown_until = getClk() + STEAL_OVERHEAD + 1;
                }
            }
        }
    }

    // Cleanup IPC resources
    cleanUpTwoCPU();
}

void cleanUpTwoCPU()
{
    // Kill child processes
    kill(pid1, SIGKILL);
    kill(pid2, SIGKILL);

    // Wait for children to exit
    waitpid(pid1, NULL, 0);
    waitpid(pid2, NULL, 0);

    // Remove message queues
    msgctl(msgq_cpu1, IPC_RMID, NULL);
    msgctl(msgq_cpu2, IPC_RMID, NULL);
    msgctl(msgq_feedback, IPC_RMID, NULL);

    // Detach and remove shared memory
    shmdt(stats);
    shmctl(shmid, IPC_RMID, NULL);
    destroyClk(false);
}

void cleanUpChild()
{
    printf("[CPU %d]: Cleaning up child resources...\n", local_cpu_id);
    if (currentProcess)
    {
        kill(currentProcess->pid, SIGKILL);
        semctl(currentProcess->semId, 0, IPC_RMID);
        free(currentProcess);
    }
    hash_table_destroy(&pcb_table);
    while (!isEmpty(&cpu_queue))
    {
        PCB *pcb = dequeue(&cpu_queue);
        if (pcb->pid > 0)
        {
            kill(pcb->pid, SIGKILL);
            semctl(pcb->semId, 0, IPC_RMID);
        }
        free(pcb);
    }
    destroyClk(false);
    exit(0);
}

void endInputTwoCPU()
{
    generator_done = true;
    kill(pid1, SIGUSR2);
    kill(pid2, SIGUSR2);
}