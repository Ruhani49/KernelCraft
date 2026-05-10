#include "MMU.h"

// RAM
frame physical_memory[NUM_FRAMES];

int to_hexa(int num)
{
    int hexadecimal = 0;
    int place = 1;

    while (num > 0)
    {
        int digit = num % 16;
        hexadecimal += digit * place;
        place *= 10;
        num /= 16;
    }

    return hexadecimal;
}

void initialize_memory()
{
    for (int i = 0; i < NUM_FRAMES; i++)
    {
        physical_memory[i].is_free = 1;
        physical_memory[i].pid = -1;
        physical_memory[i].is_page_table = 0;
        physical_memory[i].is_reserved = 0;
        physical_memory[i].page_num = -1;
        physical_memory[i].mapped_pte = NULL;
    }
    printf("[MMU] Physical memory initialized with %d frames.\n", NUM_FRAMES);
}

static int find_free_frame()
{
    for (int i = 0; i < NUM_FRAMES; i++)
    {
        if (physical_memory[i].is_free)
        {
            return i;
        }
    }
    return -1;
}

static int find_nru_victim()
{
    int target_frame = -1;
    int lowest_class = 4; // Classes are 0, 1, 2, 3

    for (int i = 0; i < NUM_FRAMES; i++)
    {
        // Skip free frames and page tables!
        if (physical_memory[i].is_free || physical_memory[i].is_page_table || physical_memory[i].is_reserved)
            continue;

        pte *entry = physical_memory[i].mapped_pte;
        int r = entry->referenced;
        int m = entry->modified;

        // Calculate class (00=0, 01=1, 10=2, 11=3)
        int class_val = (r << 1) | m;

        if (class_val < lowest_class)
        {
            lowest_class = class_val;
            target_frame = i;
        }

        // If we found a Class 0, we can't get any lower. Stop searching.
        if (lowest_class == 0)
            break;
    }

    if (target_frame == -1)
    {
        // This should never happen since we should only call this when all frames are occupied.
        fprintf(stderr, "Error: No frame available for allocation or eviction!\n");
        exit(1);
    }
    return target_frame;
}

static int allocate_or_evict_frame(bool *is_write_back)
{
    *is_write_back = 0;

    int frame = find_free_frame();
    if (frame != -1)
    {
        logMemory(MEM_FREE_PHYS, -1, -1, frame);
        return frame; // Found a free one, no penalty!
    }

    // Memory is full, we must evict!
    frame = find_nru_victim();
    pte *victim_pte = physical_memory[frame].mapped_pte;

    // Is the victim modified?
    if (victim_pte->modified == 1)
    {
        *is_write_back = 1;
        logMemory(MEM_SWAP_OUT, physical_memory[frame].pid, -1, frame);
    }

    // Unmap the victim
    victim_pte->valid = 0;
    victim_pte->frame_number = -1;

    return frame;
}

void allocate_initial_process_memory(PCB *pcb)
{
    bool is_write_back = 0;
    int pt_frame = allocate_or_evict_frame(&is_write_back);
    printf("[MMU.c]: Allocating page table for process %d at frame %d at time %d\n", pcb->id, pt_frame, getClk());

    physical_memory[pt_frame].is_free = 0;
    physical_memory[pt_frame].pid = pcb->id;
    physical_memory[pt_frame].is_page_table = 1;
    physical_memory[pt_frame].mapped_pte = NULL;

    pcb->page_table_frame_number = pt_frame;
    pcb->page_table = (pte *)malloc(pcb->limit * sizeof(pte));
    printf("[MMU.c]: Allocated page table for process %d with limit %d at time %d\n", pcb->id, pcb->limit, getClk());
    
    for (int i = 0; i < pcb->limit; i++)
    {
        pcb->page_table[i].valid = 0;
        pcb->page_table[i].referenced = 0;
        pcb->page_table[i].modified = 0;
        pcb->page_table[i].frame_number = -1;
    }

    int page_0_frame = allocate_or_evict_frame(&is_write_back);

    physical_memory[page_0_frame].is_free = 0;
    physical_memory[page_0_frame].pid = pcb->id;
    physical_memory[page_0_frame].is_page_table = 0;
    physical_memory[page_0_frame].mapped_pte = &pcb->page_table[0];
    physical_memory[page_0_frame].page_num = 0;

    printf("[MMU.c]: Loading initial page for process %d at frame %d at time %d\n", pcb->id, page_0_frame, getClk());
    logMemory(MEM_DISK_LOAD, pcb->id, pcb->base + 0, page_0_frame);

    pcb->page_table[0].valid = 1;
    pcb->page_table[0].frame_number = page_0_frame;

    printf("[MMU.c]: Allocated initial memory for process %d: page table at frame %d, first page at frame %d at time %d\n", pcb->id, pt_frame, page_0_frame, getClk());
}

int process_memory_request(PCB *pcb, int requested_address, int is_write, int *frame_to_load)
{
    int penalty_ticks = 0;
    int requested_page = requested_address / PAGE_SIZE;

    // Check if process is trying to access an address outside its limit
    if (requested_page < 0 || requested_page >= pcb->limit)
    {
        printf("[MMU.c]: Error: Process %d requested invalid address 0x%X at time %d\n", pcb->id, requested_address, getClk());
        return 0;
    }

    if (pcb->page_table[requested_page].valid == 1)
    {
        // Hit
        printf("[MMU.c]: Process %d requested page %d at time %d. Hit!\n", pcb->id, requested_page, getClk());
        access_page(pcb, requested_page, is_write);
        return penalty_ticks;
    }
    else
    {
        // Miss
        printf("[MMU.c]: Process %d requested page %d at time %d. Miss! Handling page fault...\n", pcb->id, requested_page, getClk());
        penalty_ticks = 10;
        logMemory(MEM_PAGE_FAULT, pcb->id, to_hexa(requested_address), -1);
        bool is_write_back = handle_page_fault(pcb, requested_page, frame_to_load);
        access_page(pcb, requested_page, is_write);
        if (is_write_back)
        {
            penalty_ticks += 10;
        }
        return penalty_ticks;
    }
}

void access_page(PCB *pcb, int page_num, int is_write)
{
    pcb->page_table[page_num].referenced = 1;
    if (is_write)
    {
        pcb->page_table[page_num].modified = 1;
    }
}

bool handle_page_fault(PCB *pcb, int requested_page, int *frame_to_load)
{

    bool is_write_back = 0;
    int frame_to_use = allocate_or_evict_frame(&is_write_back);

    // Assign the new page to the frame
    physical_memory[frame_to_use].is_free = 0;
    physical_memory[frame_to_use].pid = pcb->id;
    physical_memory[frame_to_use].is_page_table = 0;
    physical_memory[frame_to_use].is_reserved = 1;
    physical_memory[frame_to_use].page_num = requested_page;
    physical_memory[frame_to_use].mapped_pte = &pcb->page_table[requested_page];

    // Update the faulting process's page table
    pcb->page_table[requested_page].valid = 1;
    pcb->page_table[requested_page].frame_number = frame_to_use;
    pcb->page_table[requested_page].referenced = 0;
    pcb->page_table[requested_page].modified = 0;

    *frame_to_load = frame_to_use;

    return is_write_back;
}

// Called every K quantum to reset R bits for NRU
void reset_nru_bits()
{
    for (int i = 0; i < NUM_FRAMES; i++)
    {
        if (!physical_memory[i].is_free && !physical_memory[i].is_page_table)
        {
            physical_memory[i].mapped_pte->referenced = 0;
        }
    }
}

void free_process_memory(PCB *pcb)
{

    for (int i = 0; i < pcb->limit; i++)
    {
        if (pcb->page_table[i].valid)
        {
            int fn = pcb->page_table[i].frame_number;
            physical_memory[fn].is_free = 1;
            physical_memory[fn].mapped_pte = NULL;
        }
    }

    physical_memory[pcb->page_table_frame_number].is_free = 1;
    physical_memory[pcb->page_table_frame_number].mapped_pte = NULL;

    free(pcb->page_table); // should free limit * sizeof(pte) bytes
}

void unreserve_frame(int frame_number)
{
    physical_memory[frame_number].is_reserved = 0;
}

void logMemory(int logType, int proc_id, int addr, int pageNum)
{
    FILE *f = fopen(MEMORY_LOG, "a");
    if (!f)
    {
        perror("fopen memory.log");
        return;
    }

    switch (logType)
    {
    case MEM_PAGE_FAULT:
        fprintf(f, "PageFault upon VA 0x%d from process %d\n", addr, proc_id);
        break;
    case MEM_FREE_PHYS:
        fprintf(f, "Free Physical page %d allocated\n", pageNum);
        break;
    case MEM_SWAP_OUT:
        fprintf(f, "Swapping out page %d to disk\n", pageNum);
        break;
    case MEM_DISK_LOAD:
        fprintf(f, "At time %d disk address %d for process %d is loaded into memory page %d.\n", getClk(), addr, proc_id, pageNum);
        break;
    default:
        fprintf(f, "Unknown memory log type %d\n", logType);
        break;
    }

    fclose(f);
}
