#ifndef HASH_TABLE_H
#define HASH_TABLE_H

#include "MMU.h"
#include <stdlib.h>
#include <stdbool.h>

typedef struct PCB PCB;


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
    int count;
    HashNode** buckets;
} HashTable;

/**
 * @brief Computes the hash index for a given ID.
 * * @param id The ID to hash.
 * @param table_size The number of buckets in the hash table.
 * @return The calculated bucket index.
 */
int hash_table_hash(int id, int table_size);

/**
 * @brief Creates and initializes a new hash table.
 * * @param size The number of buckets for the hash table.
 * @return A pointer to the newly allocated HashTable, or NULL on memory allocation failure.
 */
void initialize_hash_table(HashTable * table, int size);

/**
 * @brief Inserts a PCB pointer into the hash table.
 * * @param table Pointer to the hash table.
 * @param pcb Pointer to the PCB to insert. The PCB must contain a valid 'id' field.
 */
void hash_table_insert(HashTable* table, PCB* pcb);

/**
 * @brief Searches for a PCB in the hash table by its PID.
 * * @param table Pointer to the hash table.
 * @param pid The process ID to search for.
 * @return A pointer to the PCB with the matching PID, or NULL if not found.
 */
PCB* hash_table_search(HashTable* table, int pid);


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
 * @brief Gets the current count of PCBs in the hash table.
 * @param table Pointer to the hash table.
 * @return The number of PCBs currently in the hash table.
 */
int hash_table_get_count(HashTable* table);


/**
 * @brief Rehashes a PCB from its ID to its PID.
 * @param table Pointer to the hash table.
 * @param old_id The PCB ID value before it changed.
 * @param new_id The PCB PID value after it changed.
 * @return true if a matching node was found and rehashed, otherwise false.
 */
// bool hash_table_rehash(HashTable* table, int old_id, int new_id);

/**
 * @brief Destroys the hash table and frees all associated internal memory.
 * * @note This function frees all hash nodes and the bucket array itself, 
 * but it does NOT free the PCBs. PCBs have to be feed separately.
 * * @param table Pointer to the hash table to destroy.
 */
void hash_table_destroy(HashTable* table);

#endif // HASH_TABLE_H