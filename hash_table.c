#include "hash_table.h"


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


int hash_table_hash(int pid, int table_size) {
    return pid % table_size;
}

HashTable* hash_table_create(int size) {
    HashTable* table = (HashTable*)malloc(sizeof(HashTable));
    if (!table) return NULL;

    table->size = size;
    table->buckets = (HashNode**)calloc(size, sizeof(HashNode*));

    if (!table->buckets) {
        free(table);
        return NULL;
    }

    return table;
}

void hash_table_insert(HashTable* table, PCB* pcb) {
    if (!table || !pcb) return;

    int index = hash_table_hash(pcb->pid, table->size);

    HashNode* new_node = (HashNode*)malloc(sizeof(HashNode));
    if (!new_node) return;

    new_node->pcb = pcb;

    new_node->next = table->buckets[index];
    table->buckets[index] = new_node;
}

bool hash_table_exists(HashTable* table, int pid) {
    if (!table) return false;

    int index = hash_table_hash(pid, table->size);
    HashNode* current = table->buckets[index];

    while (current != NULL) {
        if (current->pcb->pid == pid) {
            return true;
        }
        current = current->next;
    }

    return false;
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
                // It is the first node in the bucket
                table->buckets[index] = current->next;
            } else {
                // It is in the middle or at the end
                prev->next = current->next;
            }

            // Free the hash node container
            free(current);
            return;
        }
        prev = current;
        current = current->next;
    }
}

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
    free(table);
}
