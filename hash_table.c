#include "hash_table.h"
#include "MMU.h"
#include <stdio.h>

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
    int semId;
    pte *page_table;
    int base;
    int limit;
    int page_table_frame_number;
} PCB;


int hash_table_hash(int id, int table_size) {
    return id % table_size;
}

void initialize_hash_table(HashTable * table, int size) {
    
    table->size = size;
    table->count = 0;
    table->buckets = (HashNode**)calloc(size, sizeof(HashNode*));
}

void hash_table_insert(HashTable *table, PCB *pcb)
{
    if (!table || !pcb)
        return;
    int index;
    if (pcb->pid < 0)
    {
        index = hash_table_hash(pcb->id, table->size);
    }
    else
    {
        index = hash_table_hash(pcb->pid, table->size);
    }
    HashNode *new_node = (HashNode *)malloc(sizeof(HashNode));
    if (!new_node)
        return;

    new_node->pcb = pcb;

    new_node->next = table->buckets[index];
    table->buckets[index] = new_node;
    table->count++;
}

PCB* hash_table_search(HashTable* table, int pid) {
    if (!table) return NULL;

    int index = hash_table_hash(pid, table->size);
    HashNode* current = table->buckets[index];

    while (current != NULL) {
        printf("[hash_table.c]: Searching for PID %d, checking PCB with PID %d\n", pid, current->pcb->pid);
        if (current->pcb->pid == pid) {
            return current->pcb;
        }
        current = current->next;
    }

    return NULL;
}

void hash_table_delete(HashTable* table, int pid) {
    if (!table) return;

    int index = hash_table_hash(pid, table->size);
    HashNode* current = table->buckets[index];
    HashNode* prev = NULL;

    while (current != NULL) {
        if (current->pcb->pid == pid) {
            // Unlink the node from the chain
            if (prev == NULL) {
                table->buckets[index] = current->next;
            } else {
                prev->next = current->next;
            }

            // Free the hash node container
            free(current);
            table->count--;
            return;
        }
        prev = current;
        current = current->next;
    }
}

int hash_table_get_count(HashTable* table) {
    if (!table) return 0;
    return table->count;
}


// bool hash_table_rehash(HashTable *table, int old_id, int new_id)
// {
//     if (!table || table->size <= 0)
//     {
//         printf("[hash_table.c]: Error: Invalid hash table for rehashing\n");
//         return false;
//     }
//     int old_index = hash_table_hash(old_id, table->size);
//     HashNode *current = table->buckets[old_index];
//     HashNode *prev = NULL;

//     while (current != NULL)
//     {
//         if (current->pcb && current->pcb->id == old_id)
//         {
//             int new_index = hash_table_hash(new_id, table->size);

//             if (prev == NULL)
//             {
//                 table->buckets[old_index] = current->next;
//             }
//             else
//             {
//                 prev->next = current->next;
//             }

//             current->next = table->buckets[new_index];
//             table->buckets[new_index] = current;

//             printf("[hash_table.c]: Rehashed PCB with old ID %d to new ID %d\n", old_id, new_id);
//             return true;
//         }

//         prev = current;
//         current = current->next;
//     }

//     printf("[hash_table.c]: Failed to rehash PCB with old ID %d to new ID %d\n", old_id, new_id);
//     return false;
// }

void hash_table_destroy(HashTable* table) {
    if (!table) return;

    for (int i = 0; i < table->size; i++) {
        HashNode* current = table->buckets[i];
        while (current != NULL) {
            HashNode* temp = current;
            current = current->next;
            free(temp);
        }
    }

    free(table->buckets);
}
