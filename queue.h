#ifndef QUEUE_H
#define QUEUE_H

#include "MMU.h"
#include <stdlib.h>

typedef short bool;

typedef struct PCB PCB;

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

/**
 * @brief Initializes a queue to the empty state.
 *
 * @param q Pointer to the queue to initialize.
 */
void initializeQueue(Queue *q);

/**
 * @brief Checks whether a queue contains no elements.
 *
 * @param q Pointer to the queue.
 * @return Non-zero if the queue is empty, otherwise zero.
 */
int isEmpty(Queue *q);

/**
 * @brief Returns the number of elements currently stored in the queue.
 *
 * @param q Pointer to the queue.
 * @return Current queue size.
 */
size_t queueSize(Queue *q);

/**
 * @brief Computes the total waiting time of all PCBs in the queue.
 *
 * @param q Pointer to the queue.
 * @return Sum of the waitTime values of all queued PCBs.
 */
int totalRemainingTime(Queue *q);

/**
 * @brief Inserts an element at the rear of the queue.
 *
 * @param q Pointer to the queue.
 * @param value PCB pointer to enqueue.
 */
void enqueue(Queue *q, PCB *value);

/**
 * @brief Inserts an element ordered by priority.
 *
 * Lower numeric values indicate higher priority.
 *
 * @param q Pointer to the queue.
 * @param value PCB pointer to enqueue.
 * @param priority Priority value associated with the node.
 */
void enqueueByPriority(Queue *q, PCB *value, int priority);

/**
 * @brief Removes and returns the front element of the queue.
 *
 * @param q Pointer to the queue.
 * @return The removed PCB pointer, or NULL if the queue is empty.
 */
PCB *dequeue(Queue *q);

/**
 * @brief Removes and returns the rear element of the queue.
 *
 * @param q Pointer to the queue.
 * @return The removed PCB pointer, or NULL if the queue is empty.
 */
PCB *dequeueBack(Queue *q);


/**
 * @brief Returns the front element without removing it.
 *
 * @param q Pointer to the queue.
 * @return Front PCB pointer, or NULL when the queue is empty.
 */
PCB *peek(Queue *q);

/**
 * @brief Returns the rear element without removing it.
 *
 * @param q Pointer to the queue.
 * @return Rear PCB pointer, or NULL when the queue is empty.
 */
PCB *peekBack(Queue *q);

/**
 * @brief Searches for a PCB by its OS process id.
 *
 * @param q Pointer to the queue.
 * @param pid Process id to search for.
 * @return Matching PCB pointer, or NULL if not found.
 */
PCB *searchByPID(Queue *q, int pid);

/**
 * @brief Deletes a queue element by pid and frees its PCB.
 *
 * @param q Pointer to the queue.
 * @param pid Process id to delete.
 * @return 1 when an element is removed, otherwise 0.
 */
bool deleteByPID(Queue *q, int pid);



#endif

