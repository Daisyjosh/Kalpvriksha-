#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <ctype.h>

#define HASH_TABLE_SIZE 2003
#define NAME_SIZE 64
#define LINE_SIZE 256

typedef enum{
    NEW,
    READY,
    RUNNING,
    WAITING,
    TERMINATED
} State;

typedef struct PCB{
    int pid;
    char name[NAME_SIZE];
    int cpu_burst;
    int remaining_cpu;
    int cpu_executed;
    int io_start;
    int io_duration;
    int io_finish;
    int io_executed;
    int completion_time;
    int turnaround_time;
    int waiting_time;
    int killed;
    State state;
    struct PCB *hash_next;
} PCB;

typedef struct QueueNode{
    PCB *process;
    struct QueueNode *next;
} QueueNode;

typedef struct{
    QueueNode *front;
    QueueNode *rear;
} Queue;

typedef struct KillEvent{
    int pid;
    int time;
    int processed;
    struct KillEvent *next;
} KillEvent;

PCB *hashTable[HASH_TABLE_SIZE];

Queue readyQueue = {NULL, NULL};
Queue waitingQueue = {NULL, NULL};
Queue terminatedQueue = {NULL, NULL};

PCB **processList = NULL;
int processCount = 0;
int processCapacity = 0;

KillEvent *killHead = NULL;
KillEvent *killTail = NULL;

int systemClock = 0;
int hasKillEvents = 0;

PCB *runningProcess = NULL;

int isBlankLine(const char *line){
    while(*line != '\0'){
        if(!isspace((unsigned char)*line)){
            return 0;
        }
        line++;
    }
    return 1;
}

int parseInteger(const char *str, int *value){
    char *parseEnd;
    long number;

    errno = 0;
    number = strtol(str, &parseEnd, 10);

    if(str == parseEnd || *parseEnd != '\0' || errno == ERANGE || number < INT_MIN || number > INT_MAX){
        return 0;
    }

    *value = (int)number;
    return 1;
}

int hashFunction(int pid){
    int index = pid % HASH_TABLE_SIZE;

    if(index < 0){
        index += HASH_TABLE_SIZE;
    }

    return index;
}

PCB *searchHashMap(int pid){
    int index = hashFunction(pid);
    PCB *currentProcess = hashTable[index];

    while(currentProcess != NULL){
        if(currentProcess->pid == pid){
            return currentProcess;
        }
        currentProcess = currentProcess->hash_next;
    }

    return NULL;
}

void insertHashMap(PCB *process){
    int index = hashFunction(process->pid);

    process->hash_next = hashTable[index];
    hashTable[index] = process;
}

void enqueue(Queue *queue, PCB *process){
    QueueNode *newNode = malloc(sizeof(QueueNode));

    if(newNode == NULL){
        perror("Memory allocation failed");
        exit(EXIT_FAILURE);
    }

    newNode->process = process;
    newNode->next = NULL;

    if(queue->rear == NULL){
        queue->front = newNode;
        queue->rear = newNode;
    }
    else{
        queue->rear->next = newNode;
        queue->rear = newNode;
    }
}

PCB *dequeue(Queue *queue){
    if(queue->front == NULL){
        return NULL;
    }

    QueueNode *removedNode = queue->front;
    PCB *process = removedNode->process;

    queue->front = removedNode->next;

    if(queue->front == NULL){
        queue->rear = NULL;
    }

    free(removedNode);

    return process;
}

void removeFromQueue(Queue *queue, PCB *process){
    QueueNode *currentNode = queue->front;
    QueueNode *previousNode = NULL;

    while(currentNode != NULL){
        if(currentNode->process == process){
            if(previousNode == NULL){
                queue->front = currentNode->next;
            }
            else{
                previousNode->next = currentNode->next;
            }

            if(queue->rear == currentNode){
                queue->rear = previousNode;
            }

            free(currentNode);
            return;
        }

        previousNode = currentNode;
        currentNode = currentNode->next;
    }
}

void addProcess(PCB *process){
    if(processCount == processCapacity){
        int newCapacity = processCapacity == 0 ? 8 : processCapacity * 2;

        if(newCapacity < processCapacity || (size_t)newCapacity > SIZE_MAX / sizeof(PCB *)){
            fprintf(stderr, "Process capacity exceeded\n");
            exit(EXIT_FAILURE);
        }

        PCB **resizedList = realloc(processList,(size_t)newCapacity * sizeof(PCB *));

        if(resizedList == NULL){
            perror("Memory allocation failed");
            exit(EXIT_FAILURE);
        }

        processList = resizedList;
        processCapacity = newCapacity;
    }

    processList[processCount++] = process;
}

int createProcess(char *name, int pid, int cpu, int ioStart, int ioDuration){
    if(searchHashMap(pid) != NULL){
        fprintf(stderr, "Duplicate PID: %d\n", pid);
        return 0;
    }

    PCB *process = malloc(sizeof(PCB));

    if(process == NULL){
        perror("Memory allocation failed");
        return 0;
    }

    process->pid = pid;
    snprintf(process->name, NAME_SIZE, "%s", name);
    process->cpu_burst = cpu;
    process->remaining_cpu = cpu;
    process->cpu_executed = 0;
    process->io_start = ioStart;
    process->io_duration = ioDuration;
    process->io_finish = -1;
    process->io_executed = 0;
    process->completion_time = -1;
    process->turnaround_time = -1;
    process->waiting_time = -1;
    process->killed = 0;
    process->state = NEW;
    process->hash_next = NULL;

    insertHashMap(process);
    addProcess(process);

    if(ioStart == 0){
        process->state = WAITING;
        process->io_executed = 1;
        process->io_finish = ioDuration;
        enqueue(&waitingQueue, process);
    }
    else{
        process->state = READY;
        enqueue(&readyQueue, process);
    }

    return 1;
}

int addKillEvent(int pid, int time){
    KillEvent *currentEvent = killHead;

    while(currentEvent != NULL){
        if(currentEvent->pid == pid && currentEvent->time == time){
            fprintf(stderr, "Duplicate KILL event for PID %d at time %d\n", pid, time);
            return 0;
        }
        currentEvent = currentEvent->next;
    }

    KillEvent *newEvent = malloc(sizeof(KillEvent));

    if(newEvent == NULL){
        perror("Memory allocation failed");
        return 0;
    }

    newEvent->pid = pid;
    newEvent->time = time;
    newEvent->processed = 0;
    newEvent->next = NULL;

    if(killTail == NULL){
        killHead = newEvent;
        killTail = newEvent;
    }
    else{
        killTail->next = newEvent;
        killTail = newEvent;
    }

    hasKillEvents = 1;

    return 1;
}

int validateKillEvents(){
    KillEvent *currentEvent = killHead;

    while(currentEvent != NULL){
        if(searchHashMap(currentEvent->pid) == NULL){
            fprintf(stderr, "KILL event references unknown PID: %d\n", currentEvent->pid);
            return 0;
        }
        currentEvent = currentEvent->next;
    }

    return 1;
}

void terminateProcess(PCB *process, int killed){
    if(process == NULL || process->state == TERMINATED){
        return;
    }

    if(!killed && systemClock == INT_MAX){
        fprintf(stderr, "Completion time overflow\n");
        exit(EXIT_FAILURE);
    }

    removeFromQueue(&readyQueue, process);
    removeFromQueue(&waitingQueue, process);

    if(runningProcess == process){
        runningProcess = NULL;
    }

    process->state = TERMINATED;
    process->killed = killed;

    process->completion_time = killed ? systemClock : systemClock + 1;

    if(!killed){
        process->turnaround_time = process->completion_time;
        process->waiting_time = process->turnaround_time - process->cpu_burst;
    }

    enqueue(&terminatedQueue, process);
}

void processKillEvents(){
    KillEvent *currentEvent = killHead;

    while(currentEvent != NULL){
        if(!currentEvent->processed && currentEvent->time == systemClock){

            PCB *process = searchHashMap(currentEvent->pid);

            if(process != NULL && process->state != TERMINATED){
                terminateProcess(process, 1);
            }

            currentEvent->processed = 1;
        }
        currentEvent = currentEvent->next;
    }
}

void processIOCompletions(){
    QueueNode *currentNode = waitingQueue.front;
    QueueNode *previousNode = NULL;

    while(currentNode != NULL){
        PCB *process = currentNode->process;

        if(process->io_finish <= systemClock){
            QueueNode *completedNode = currentNode;

            if(previousNode == NULL){
                waitingQueue.front = currentNode->next;
            }
            else{
                previousNode->next = currentNode->next;
            }

            if(waitingQueue.rear == currentNode){
                waitingQueue.rear = previousNode;
            }

            currentNode = currentNode->next;
            free(completedNode);

            process->state = READY;
            enqueue(&readyQueue, process);
        }
        else{
            previousNode = currentNode;
            currentNode = currentNode->next;
        }
    }
}

void executeCPU(){
    if(runningProcess == NULL){
        runningProcess = dequeue(&readyQueue);

        if(runningProcess == NULL){
            return;
        }

        runningProcess->state = RUNNING;
    }

    PCB *process = runningProcess;

    process->remaining_cpu--;
    process->cpu_executed++;

    if(process->remaining_cpu == 0){
        terminateProcess(process, 0);
        return;
    }

    if(process->io_start != -1 && !process->io_executed && process->cpu_executed == process->io_start){

        process->io_executed = 1;

        if(systemClock == INT_MAX || process->io_duration > INT_MAX - systemClock - 1){
            fprintf(stderr, "I/O completion time overflow\n");
            exit(EXIT_FAILURE);
        }

        process->io_finish = systemClock + 1 + process->io_duration;

        process->state = WAITING;
        enqueue(&waitingQueue, process);
        runningProcess = NULL;
    }
}

int allProcessesTerminated(){
    for(int processIndex = 0; processIndex < processCount; processIndex++){

        if(processList[processIndex]->state != TERMINATED){
            return 0;
        }
    }

    return 1;
}

void simulateScheduler(){
    while(!allProcessesTerminated()){
        processKillEvents();

        if(allProcessesTerminated()){
            break;
        }

        processIOCompletions();
        executeCPU();

        if(systemClock == INT_MAX){
            fprintf(stderr, "System clock overflow\n");
            exit(EXIT_FAILURE);
        }

        systemClock++;
    }
}

void displayOutput(){
    printf("\n");

    if(hasKillEvents){
        printf("%-6s %-12s %-6s %-6s %-16s %-12s %-8s\n","PID", "Name", "CPU", "IO","Status","Turnaround", "Waiting");
    }
    else{
        printf("%-6s %-12s %-6s %-6s %-12s %-8s\n","PID", "Name", "CPU", "IO","Turnaround", "Waiting");
    }

    while(terminatedQueue.front != NULL){
        dequeue(&terminatedQueue);
    }

    for(int processIndex = 0; processIndex < processCount; processIndex++){
        PCB *process = processList[processIndex];

        if(hasKillEvents){
            if(process->killed){
                char status[32];

                snprintf(status, sizeof(status),
                         "KILLED at %d",
                         process->completion_time);

                printf("%-6d %-12s %-6d %-6d %-16s %-12s %-8s\n",process->pid,process->name,process->cpu_burst,process->io_duration,status,"-","-");
            }
            else{
                printf("%-6d %-12s %-6d %-6d %-16s %-12d %-8d\n",process->pid,process->name,process->cpu_burst,process->io_duration,"OK",process->turnaround_time,process->waiting_time);
            }
        }
        else{
            printf("%-6d %-12s %-6d %-6d %-12d %-8d\n",process->pid,process->name,process->cpu_burst,process->io_duration,process->turnaround_time,process->waiting_time);
        }
    }
}

void clearQueue(Queue *queue){
    while(queue->front != NULL){
        QueueNode *removedNode = queue->front;
        queue->front = removedNode->next;
        free(removedNode);
    }

    queue->rear = NULL;
}

void freeMemory(){
    clearQueue(&readyQueue);
    clearQueue(&waitingQueue);
    clearQueue(&terminatedQueue);

    for(int processIndex = 0; processIndex < processCount; processIndex++){
        free(processList[processIndex]);
    }

    free(processList);

    KillEvent *currentEvent = killHead;

    while(currentEvent != NULL){
        KillEvent *removedEvent = currentEvent;
        currentEvent = currentEvent->next;
        free(removedEvent);
    }
}

int main(){
    char inputLine[LINE_SIZE];

    while(fgets(inputLine, sizeof(inputLine), stdin) != NULL){
        if(strchr(inputLine, '\n') == NULL){
            int inputCharacter = getchar();

            if(inputCharacter != EOF){
                while(inputCharacter != '\n' && inputCharacter != EOF){
                    inputCharacter = getchar();
                }

                fprintf(stderr, "Input line is too long\n");
                freeMemory();
                return EXIT_FAILURE;
            }
        }

        if(isBlankLine(inputLine)){
            fprintf(stderr, "Empty input line\n");
            freeMemory();
            return EXIT_FAILURE;
        }

        char *tokens[6];
        int tokenCount = 0;
        char *token = strtok(inputLine, " \t\r\n");

        while(token != NULL && tokenCount < 6){
            tokens[tokenCount++] = token;
            token = strtok(NULL, " \t\r\n");
        }

        if(token != NULL){
            fprintf(stderr, "Too many input fields\n");
            freeMemory();
            return EXIT_FAILURE;
        }

        if(strcmp(tokens[0], "KILL") == 0){
            int pid, time;

            if(tokenCount != 3 || !parseInteger(tokens[1], &pid) || !parseInteger(tokens[2], &time) || pid < 0 || time < 0){
                fprintf(stderr, "Invalid KILL event\n");
                freeMemory();
                return EXIT_FAILURE;
            }

            if(!addKillEvent(pid, time)){
                freeMemory();
                return EXIT_FAILURE;
            }

            continue;
        }

        if(tokenCount != 5 ||
           strlen(tokens[0]) >= NAME_SIZE){

            fprintf(stderr, "Invalid process input\n");
            freeMemory();
            return EXIT_FAILURE;
        }

        int pid, cpu, ioStart, ioDuration;

        if(!parseInteger(tokens[1], &pid) || !parseInteger(tokens[2], &cpu) || pid < 0 || cpu <= 0){
            fprintf(stderr, "Invalid process details\n");
            freeMemory();
            return EXIT_FAILURE;
        }

        int noIO = strcmp(tokens[3], "-") == 0 && strcmp(tokens[4], "-") == 0;

        if(noIO){
            ioStart = -1;
            ioDuration = 0;
        }
        else{
            if(!parseInteger(tokens[3], &ioStart) || !parseInteger(tokens[4], &ioDuration) || ioStart < 0 || ioStart >= cpu || ioDuration < 0){
                fprintf(stderr, "Invalid I/O details\n");
                freeMemory();
                return EXIT_FAILURE;
            }
        }

        if((strcmp(tokens[3], "-") == 0) != (strcmp(tokens[4], "-") == 0)){
            fprintf(stderr, "Invalid I/O input\n");
            freeMemory();
            return EXIT_FAILURE;
        }

        if(!createProcess(tokens[0], pid, cpu, ioStart, ioDuration)){
            freeMemory();
            return EXIT_FAILURE;
        }
    }

    if(ferror(stdin)){
        fprintf(stderr, "Error while reading input\n");
        freeMemory();
        return EXIT_FAILURE;
    }

    if(!validateKillEvents()){
        freeMemory();
        return EXIT_FAILURE;
    }

    if(processCount == 0){
        printf("No processes provided.\n");
        freeMemory();
        return EXIT_SUCCESS;
    }

    simulateScheduler();
    displayOutput();
    freeMemory();

    return EXIT_SUCCESS;
}
