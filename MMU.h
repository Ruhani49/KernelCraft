#ifndef MMU_H
#define MMU_H

#include <stdio.h>
#include <stdlib.h>
#include "headers.h"
#define MEMORY_LOG "memory.log"

#define MEMORY_SIZE 512
#define PAGE_SIZE 16
#define NUM_FRAMES (MEMORY_SIZE / PAGE_SIZE)



// Page Table Entry structure
typedef struct {
    int frame_number;
    int valid;       // 1 if present in RAM, 0 if on disk
    int referenced;  // R bit
    int modified;    // M bit
} pte;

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
    int page_table_frame_number;
    pte *page_table;
    int base;
    int limit;
    int blocked_until;
    int pending_frame_number;
} PCB;

// Physical Frame Tracker structure
typedef struct {
    int is_free;       // 1 if free, 0 if occupied
    int pid;           // ID of the process occupying it
    pte *mapped_pte;   // Pointer to the PTE that maps to this frame (NULL if it's a page table frame)
    int page_num;
    int is_page_table; // 1 if this frame holds a page table (cannot be evicted)
    int is_reserved; // data is being loaded into this frame, so it cannot be evicted until loading is complete
} frame;

extern frame physical_memory[NUM_FRAMES];

void initialize_memory();
void allocate_initial_process_memory(PCB *pcb);
int process_memory_request(PCB *pcb, int requested_address, int is_write, int* frame_to_load);
static int allocate_or_evict_frame(bool *is_write_back);

void access_page(PCB *pcb, int page_num, int is_write);
bool handle_page_fault(PCB *pcb, int requested_page, int * frame_to_load);
void reset_nru_bits();
void free_process_memory(PCB *pcb);
void unreserve_frame(int frame_num);


// Memory log event types
typedef enum {
    MEM_PAGE_FAULT = 0,
    MEM_FREE_PHYS = 1,
    MEM_SWAP_OUT = 2,
    MEM_DISK_LOAD = 3
} MemoryLogType;

/// @brief Log memory-related events to memory.log
/// @param logType One of MemoryLogType
/// @param proc_id Process id related to the event (if any)
/// @param addr Virtual or disk address (semantics depend on logType)
/// @param pageNum Physical page number (semantics depend on logType)
void logMemory(int logType, int proc_id, int addr, int pageNum);
#endif