#ifndef QUEUE_H
#define QUEUE_H


#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef short bool;

typedef struct PCB
{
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

typedef struct QueueNode
{
    struct PCB *item;
    int priority;
    struct QueueNode *prev;
    struct QueueNode *next;
} QueueNode;

// Defining the Queue structure
typedef struct
{
    QueueNode *front;
    QueueNode *rear;
    size_t size;
} Queue;

static QueueNode *createNode(PCB *value, int priority)
{
    QueueNode *node = (QueueNode *)malloc(sizeof(QueueNode));
    if (node == NULL)
    {
        return NULL;
    }

    node->item = value;
    node->priority = priority;
    node->prev = NULL;
    node->next = NULL;
    return node;
}

// Function to initialize the queue
void initializeQueue(Queue *q)
{
    q->front = NULL;
    q->rear = NULL;
    q->size = 0;
}

// Function to check if the queue is empty
int isEmpty(Queue *q)
{
    return (q->size == 0);
}

size_t queueSize(Queue *q)
{
    return q->size;
}

static QueueNode *findNodeByPID(Queue *q, int pid)
{
    if (q == NULL)
    {
        return NULL;
    }

    QueueNode *current = q->front;
    while (current != NULL)
    {
        if (current->item != NULL && (current->item)->pid == pid)
        {
            return current;
        }
        current = current->next;
    }

    return NULL;
}


void enqueue(Queue *q, PCB *value)
{
    QueueNode *node = createNode(value, 0);
    if (node == NULL)
    {
        return;
    }

    if (isEmpty(q))
    {
        q->front = node;
        q->rear = node;
        q->size = 1;
        return;
    }

    node->prev = q->rear;
    q->rear->next = node;
    q->rear = node;
    q->size++;
}

void enqueueByPriority(Queue *q, PCB *value, int priority)
{
    QueueNode *node = createNode(value, priority);
    if (node == NULL)
    {
        return;
    }

    if (isEmpty(q))
    {
        q->front = node;
        q->rear = node;
        q->size = 1;
        return;
    }

    QueueNode *current = q->front;

    /* Smaller numeric priority means higher importance (e.g., 0 > 1 > 2). */
    while (current != NULL && current->priority <= priority)
    {
        current = current->next;
    }

    if (current == q->front)
    {
        node->next = q->front;
        q->front->prev = node;
        q->front = node;
        q->size++;
        return;
    }

    if (current == NULL)
    {
        node->prev = q->rear;
        q->rear->next = node;
        q->rear = node;
        q->size++;
        return;
    }

    node->prev = current->prev;
    node->next = current;
    current->prev->next = node;
    current->prev = node;
    q->size++;
}


PCB *dequeue(Queue *q)
{
    if (isEmpty(q))
    {
        return NULL;
    }

    QueueNode *oldFront = q->front;
    PCB *value = oldFront->item;

    q->front = oldFront->next;
    if (q->front != NULL)
    {
        q->front->prev = NULL;
    }
    else
    {
        q->rear = NULL;
    }

    free(oldFront);
    q->size--;
    return value;
}

PCB *dequeueBack(Queue *q)
{
    if (isEmpty(q))
    {
        return NULL;
    }

    QueueNode *oldRear = q->rear;
    PCB *value = oldRear->item;

    q->rear = oldRear->prev;
    if (q->rear != NULL)
    {
        q->rear->next = NULL;
    }
    else
    {
        q->front = NULL;
    }

    free(oldRear);
    q->size--;
    return value;
}



// Function to get the element at the front of the queue
// (Peek operation)
PCB *peek(Queue *q)
{
    return q->front != NULL ? q->front->item : NULL;
}

PCB *peekBack(Queue *q)
{
    if (isEmpty(q))
    {
        return NULL;
    }
    return q->rear->item;
}

PCB *searchByPID(Queue *q, int pid)
{
    QueueNode *node = findNodeByPID(q, pid);
    return node != NULL ? node->item : NULL;
}

bool deleteByPID(Queue *q, int pid)
{
    QueueNode *node = findNodeByPID(q, pid);
    if (node == NULL)
    {
        return 0;
    }

    if (node->prev != NULL)
    {
        node->prev->next = node->next;
    }
    else
    {
        q->front = node->next;
    }

    if (node->next != NULL)
    {
        node->next->prev = node->prev;
    }
    else
    {
        q->rear = node->prev;
    }

    PCB *value = node->item;
    free(node);
    q->size--;
    free(value);
    return 1;
}



#endif

