#include "headers.h"
#include "queue.h"

#define WAITING 0
#define RUNNING 1
#define FINISHED 2
Queue ready;

bool generator_done=false;
typedef struct PCB{
    int id;
    int pid;
    int arrival;
    int runTime;
    int startTime;
    int remainingTime;
    int waitTime;
    int priority;
    int state;
} PCB;

struct msgbuff
{
    long mtype;
    int client_id;
    struct process process;
};

void createProcess(struct msgbuff message){
            struct process process = message.process;
            PCB *block = (PCB *)malloc(sizeof(PCB));

            if (!block) {
                perror("malloc PCB");
                return;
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

            int pid = fork();
            if (pid == -1) {
                perror("fork");
                free(block);
                return;
            }

            if (pid == 0) {
                char remainingTime[16];
                snprintf(remainingTime, sizeof(remainingTime), "%d", block->remainingTime);
                execl("./process.out", "./process.out", remainingTime, (char *)NULL);
                perror("execl process.out");
                exit(1);
            }

            block->pid = pid;
            if (kill(pid, SIGSTOP) == -1) {
                perror("kill SIGSTOP");
            }

            enqueue(&ready, block);
}


PCB* currentProcess=NULL;

const char* stateToString(int state) {
    switch (state) {
        case WAITING:  return "waiting";
        case RUNNING:  return "running";
        case FINISHED: return "finished";
        default:       return "unknown";
    }
}

void Log(const PCB *pcb, int TA, float WTA) {
    if (!pcb) {
        return;
    }

    FILE* myFile = fopen("scheduler.log", "a");
    if (!myFile) {
        perror("fopen scheduler.log");
        return;
    }

    fprintf(myFile,
            "At time %d process %d state %s arr %d total %d remain %d wait %d",
            getClk(), pcb->id, stateToString(pcb->state), pcb->arrival,
            pcb->runTime, pcb->remainingTime, pcb->waitTime);

    if (pcb->state == FINISHED) {
        fprintf(myFile, " TA %d WTA %.2f", TA, WTA);
    }

    fprintf(myFile, "\n");
    fclose(myFile);
}

void processFinished(int signum){
    //TODO
    // int finishTime=getClk();

}



void FCFS(){
    //TODO

    /*initClk();
    int msgq_id;
    initializeQueue(&ready);
    msgq_id = create_scheduler_queue();
    if (msgq_id == -1)
    {
        perror("Error in create word queue");
        exit(-1);
    }
    struct msgbuff message;
    int rec_val;   
    while(!isEmpty(&ready)&&!generator_done){
        int currentTime=getClk();
        rec_val = msgrcv(msgq_id, &message, sizeof(message.process), 1, IPC_NOWAIT | MSG_NOERROR);
        if(rec_val!=-1){
            createProcess(message);
        }
        if(!currentProcess){
            int currentTime=getClk();
            while(currentTime==getClk());
            currentProcess=peek(&ready);
            if(currentProcess){
                dequeue(&ready);
                currentProcess->state=RUNNING;
                kill(currentProcess->pid,SIGCONT);
            }
        }
    }
    destroyClk(true);*/
}

void HPF(){
    //TODO
}

void RR(){
    //TODO
}

void TwoCPU(){
    //TODO
}

int main(int argc, char * argv[])
{

    signal(SIGUSR1,processFinished);//TODO
    
    if(argc>1){
        char* algorithm=argv[2];
        if(strcmp(algorithm,"0")){
            FCFS();
        }else if(strcmp(algorithm,"1")){
            HPF();
        }
        else if(strcmp(algorithm,"2")){
            RR();
        }else if(strcmp(algorithm,"3")){
            TwoCPU();
        }else{
            printf("Invalid algorithm\n");
        }
        //TODO implement the scheduler :)
        //upon termination release the clock resources.      
    } else {
        printf("invalid input\n");
    }
}
