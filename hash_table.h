#ifndef HASH_TABLE_H
#define HASH_TABLE_H

#include <stdlib.h>
#include <stdbool.h>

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


/**
 * @brief A node in the hash table's linked list for collision resolution.
 */
typedef struct HashNode {
    PCB* pcb;
    struct HashNode* next;
} HashNode;

/**
 * @brief The Hash Table structure.
 */
typedef struct HashTable {
    int size;
    HashNode** buckets;
} HashTable;

/**
 * @brief Computes the hash index for a given PID.
 * * @param pid The process ID to hash.
 * @param table_size The number of buckets in the hash table.
 * @return The calculated bucket index.
 */
int hash_table_hash(int pid, int table_size);

/**
 * @brief Creates and initializes a new hash table.
 * * @param size The number of buckets for the hash table.
 * @return A pointer to the newly allocated HashTable, or NULL on memory allocation failure.
 */
HashTable* hash_table_create(int size);

/**
 * @brief Inserts a PCB pointer into the hash table.
 * * @param table Pointer to the hash table.
 * @param pcb Pointer to the PCB to insert. The PCB must contain a valid 'pid' field.
 */
void hash_table_insert(HashTable* table, PCB* pcb);

/**
 * @brief Checks if a process with the given PID exists in the hash table.
 * * @param table Pointer to the hash table.
 * @param pid The process ID to search for.
 * @return true if a PCB with the matching PID is found, false otherwise.
 */
bool hash_table_exists(HashTable* table, int pid);

/**
 * @brief Deletes a PCB from the hash table by its PID.
 * * @note This function removes the node from the hash table and frees the 
 * node's memory, but it does NOT free the actual PCB memory. The caller 
 * is responsible for freeing the PCB data.
 * * @param table Pointer to the hash table.
 * @param pid The process ID of the PCB to remove.
 */
void hash_table_delete(HashTable* table, int pid);

/**
 * @brief Destroys the hash table and frees all associated internal memory.
 * * @note This function frees all hash nodes and the bucket array itself, 
 * but it does NOT free the PCBs. Ensure you clean up your PCBs separately.
 * * @param table Pointer to the hash table to destroy.
 */
void hash_table_destroy(HashTable* table);

#endif // HASH_TABLE_H