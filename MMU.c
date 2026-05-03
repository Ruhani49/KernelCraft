#include "MMU.h"

// RAM
frame physical_memory[NUM_FRAMES];

void initialize_memory() {
    for (int i = 0; i < NUM_FRAMES; i++) {
        physical_memory[i].is_free = 1;
        physical_memory[i].pid = -1;
        physical_memory[i].is_page_table = 0;
        physical_memory[i].mapped_pte = NULL;
    }
    printf("[MMU] Physical memory initialized with %d frames.\\n", NUM_FRAMES);
}

static int find_free_frame() {
    for (int i = 0; i < NUM_FRAMES; i++) {
        if (physical_memory[i].is_free) {
            return i;
        }
    }
    return -1; // TODO: No free frames (Requires NRU swapping later)
}


int allocate_initial_process_memory(PCB *pcb) {
    int pt_frame = find_free_frame();
    if (pt_frame == -1) return 0;
    
    physical_memory[pt_frame].is_free = 0;
    physical_memory[pt_frame].pid = pcb->pid;
    physical_memory[pt_frame].is_page_table = 1;
    
    pcb->page_table_frame_number = pt_frame;
    pcb->page_table = (pte *)malloc(pcb->limit * sizeof(pte));
    
    for (int i = 0; i < pcb->limit; i++) {
        pcb->page_table[i].valid = 0;
        pcb->page_table[i].referenced = 0;
        pcb->page_table[i].modified = 0;
        pcb->page_table[i].frame_number = -1;
    }

    int page_0_frame = find_free_frame();
    if (page_0_frame == -1) {
        physical_memory[pt_frame].is_free = 1;
        free(pcb->page_table);
        return 0;
    }

    physical_memory[page_0_frame].is_free = 0;
    physical_memory[page_0_frame].pid = pcb->pid;
    physical_memory[page_0_frame].is_page_table = 0;
    physical_memory[page_0_frame].mapped_pte = &pcb->page_table[0];

    pcb->page_table[0].valid = 1;
    pcb->page_table[0].frame_number = page_0_frame;
    pcb->page_table[0].referenced = 1;

    return 1;
}


void access_page(PCB *pcb, int page_num, int is_write) {
    pcb->page_table[page_num].referenced = 1;
    if (is_write) {
        pcb->page_table[page_num].modified = 1;
    }
}

static int find_nru_victim() {
    int target_frame = -1;
    int lowest_class = 4; // Classes are 0, 1, 2, 3

    for (int i = 0; i < NUM_FRAMES; i++) {
        // Skip free frames and page tables!
        if (physical_memory[i].is_free || physical_memory[i].is_page_table) continue;

        pte *entry = physical_memory[i].mapped_pte;
        int r = entry->referenced;
        int m = entry->modified;
        
        // Calculate class (00=0, 01=1, 10=2, 11=3)
        int class_val = (r << 1) | m; 

        if (class_val < lowest_class) {
            lowest_class = class_val;
            target_frame = i;
        }
        
        // If we found a Class 0, we can't get any lower. Stop searching.
        if (lowest_class == 0) break; 
    }
    return target_frame;
}

int handle_page_fault(PCB *pcb, int requested_page) {
    int frame_to_use = find_free_frame();
    
    // If memory is full, run NRU
    int write_back_needed = 0;
    if (frame_to_use == -1) {
        frame_to_use = find_nru_victim();
        pte *victim_pte = physical_memory[frame_to_use].mapped_pte;

        // Check if we are evicting a modified page
        if (victim_pte->modified == 1) {
            write_back_needed = 1; 
        }
        
        // Update victim's page table to show it's no longer in RAM
        victim_pte->valid = 0; 
        victim_pte->frame_number = -1;
        
        
        logMemory(MEM_SWAP_OUT, pcb->pid, -1, frame_to_use);
    }

    // Assign the new page to the frame
    physical_memory[frame_to_use].is_free = 0;
    physical_memory[frame_to_use].pid = pcb->pid;
    physical_memory[frame_to_use].is_page_table = 0;
    physical_memory[frame_to_use].mapped_pte = &pcb->page_table[requested_page];

    logMemory(MEM_DISK_LOAD, pcb->pid, requested_page * PAGE_SIZE, frame_to_use); // TODO log actual disk address this is wrong

    // Update the faulting process's page table
    pcb->page_table[requested_page].valid = 1;
    pcb->page_table[requested_page].frame_number = frame_to_use;
    pcb->page_table[requested_page].referenced = 1;
    pcb->page_table[requested_page].modified = 0;

    return write_back_needed;
}


// Called every K quantity of time to reset R bits for NRU
void reset_nru_bits() {
    for (int i = 0; i < NUM_FRAMES; i++) {
        if (!physical_memory[i].is_free && !physical_memory[i].is_page_table) {
            physical_memory[i].mapped_pte->referenced = 0;
        }
    }
}

void free_process_memory(PCB *pcb) {
    // 1. Free all data pages
    for (int i = 0; i < pcb->limit; i++) {
        if (pcb->page_table[i].valid) {
            int fn = pcb->page_table[i].frame_number;
            physical_memory[fn].is_free = 1;
            physical_memory[fn].mapped_pte = NULL;
        }
    }
    
    // 2. Free the Page Table frame itself
    physical_memory[pcb->page_table_frame_number].is_free = 1;
    physical_memory[pcb->page_table_frame_number].mapped_pte = NULL;
    // 3. Free the malloc'd memory to prevent leaks
    free(pcb->page_table);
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
        fprintf(f, "# PageFault upon VA \"%d\" from process \"%d\"\n", addr, proc_id);
        break;
    case MEM_FREE_PHYS:
        fprintf(f, "# Free Physical page \"%d\" allocated\n", pageNum);
        break;
    case MEM_SWAP_OUT:
        fprintf(f, "# Swapping out page \"%d\" to disk\n", pageNum);
        break;
    case MEM_DISK_LOAD:
        fprintf(f, "# At time \"%d\" disk address \"%d\" for process \"%d\" is loaded into memory page \"%d\".\n", getClk(), addr, proc_id, pageNum);
        break;
    default:
        fprintf(f, "# Unknown memory log type %d\n", logType);
        break;
    }

    fclose(f);
}