// C Program to demonstrate how to Implement a queue
#ifndef QUEUE_H
#define QUEUE_H

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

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

static QueueNode *createNode(struct PCB *value, int priority)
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

// Function to check if the queue is full
int isFull(Queue *q)
{
    (void)q;
    return 0;
}

size_t queueSize(Queue *q)
{
    return q->size;
}

void enqueueFront(Queue *q, struct PCB *value)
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

    node->next = q->front;
    q->front->prev = node;
    q->front = node;
    q->size++;
}

void enqueueBack(Queue *q, struct PCB *value)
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

void enqueueByPriority(Queue *q, struct PCB *value, int priority)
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

// Function to add an element to the queue (Enqueue
// operation)
void enqueue(Queue *q, struct PCB *value)
{
    enqueueBack(q, value);
}

struct PCB *dequeueFront(Queue *q)
{
    if (isEmpty(q))
    {
        return NULL;
    }

    QueueNode *oldFront = q->front;
    struct PCB *value = oldFront->item;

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

struct PCB *dequeueBack(Queue *q)
{
    if (isEmpty(q))
    {
        return NULL;
    }

    QueueNode *oldRear = q->rear;
    struct PCB *value = oldRear->item;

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

// Function to remove an element from the queue (Dequeue
// operation)
void dequeue(Queue *q)
{
    (void)dequeueFront(q);
}

// Function to get the element at the front of the queue
// (Peek operation)
struct PCB *peek(Queue *q)
{
    return q->front != NULL ? q->front->item : NULL;
}

struct PCB *peekFront(Queue *q)
{
    if (isEmpty(q))
    {
        return NULL;
    }
    return q->front->item;
}

struct PCB *peekBack(Queue *q)
{
    if (isEmpty(q))
    {
        return NULL;
    }
    return q->rear->item;
}

// Function to print the current queue
void printQueue(Queue *q)
{
    if (isEmpty(q))
    {
        return;
    }

    QueueNode *current = q->front;
    while (current != NULL)
    {
        if (current->item != NULL)
        {
            printf("%p ", (void *)current->item);
        }
        current = current->next;
    }
    printf("\n");
}

#endif

