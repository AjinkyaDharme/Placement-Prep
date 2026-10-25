#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "proc.h"

int free_swap_slots[NSWAPSLOTS];

void swapinit() {
    for (int i = 0; i < NSWAPSLOTS; i++) {
        free_swap_slots[i] = 1;
    }
}

void mark_swap_slot_free(uint blockno) {
    int slot_index = (blockno - SWAP_SLOT_START) / 8;
    free_swap_slots[slot_index] = 1;
}

void mark_swap_slot_used(uint blockno) {
    int slot_index = (blockno - SWAP_SLOT_START) / 8;
    free_swap_slots[slot_index] = 0;
}

pte_t* get_victim_page(struct proc *p) {
    pde_t *pgdir = p->pgdir;
    uint pde_lim = PDX(p->sz) + 1;  // only scan PDEs the process actually uses

    for (int retries = 0; retries < 10; retries++) {
        for (uint i = 0; i < pde_lim; i++) {
            if (!(pgdir[i] & PTE_P))
                continue;

            pte_t *pte = (pte_t*) P2V(PTE_ADDR(pgdir[i]));
            // last PDE may be partially filled — don't scan beyond proc->sz
            uint pte_lim = (i == PDX(p->sz)) ? PTX(p->sz) + 1 : NPTENTRIES;
            for (uint j = 0; j < pte_lim; j++) {
                if ((pte[j] & PTE_P) && !(pte[j] & PTE_A) && (pte[j] & PTE_U)) {
                    return &pte[j];
                }
            }
        }
        clear_proc_access_bits(p);
    }
    panic("No victim page found");
}

void swap_out_page(pte_t *page) {
    /* -------------------------------------------------------------- */
    /* TODO: Implement this function */
    /* Your code here */
    /* -------------------------------------------------------------- */


    /* ---------------------< MY DESIGN DESCISIONS >----------------------
    0.Find the slot which is free for swapping.
    1.Copy the contents to disk for the complete page.
    2.Free the page using move_page_memory_to_disk()
        what should the `dev` be? ROOTDEV?
    3.Mark the page entry ~PTE_P
    4.Change the

    -----------------------------< ENDS HERE >--------------------------*/
    uint blockno = 0;
    for(uint slot = 0; slot < NSWAPSLOTS; slot++){
        if(free_swap_slots[slot] == 1){
            blockno = SWAP_SLOT_START + slot * 8;
            break;
        }
    }
    if(blockno == 0)
        panic("No swap slot free in the disk");

    uint pa = PTE_ADDR(*page);
    char *va = P2V(pa);
    move_page_memory_to_disk(ROOTDEV, va, blockno);
    mark_swap_slot_used(blockno);

    uint flags = (PTE_FLAGS(*page) & ~PTE_P) | PTE_SO;
    *page = (blockno << PTXSHIFT) | flags;
    kfree(va);
    lcr3(V2P(myproc()->pgdir));  // flush stale TLB entry for the evicted page
    // This is not required because page swapping out was taking lots of time due to I/O
    // during that time there was a lot of context switch happening due to sleep syscall and wakeup for pid4
    // so eachtime due to swtchuvm, the lcr3 was reloaded causing invalidations automatically.
}

void swap_out_victim_page(void)
{
    struct proc *victim_proc = get_victim_proc();
    victim_proc -> rss -= PGSIZE;

    pte_t *victim_page = get_victim_page(victim_proc);

    swap_out_page(victim_page);
}

void swap_in_page(void) {
    uint fault_page_va = PGROUNDDOWN(rcr2());
    struct proc *p = myproc();

    /* -------------------------------------------------------------- */
    /* TODO: Implement this function */
    /* Your code here */
    /* -------------------------------------------------------------- */

    
    /* ---------------------< MY DESIGN DESCISIONS >----------------------
    


    -----------------------------< ENDS HERE >--------------------------*/
    

    pte_t *pte = walkpgdir(p->pgdir, (char*)fault_page_va,0);
    if(pte && ((*pte & PTE_P) == 0) && (*pte & PTE_U) && (*pte & PTE_SO)){
        uint blockno = PTE_ADDR(*pte) >> PTXSHIFT;
        
        char *new_va = kalloc();
        if(new_va == 0)
            panic("swap_in: out of memory");

        move_page_disk_to_memory(ROOTDEV, new_va, blockno);

        uint flags = PTE_FLAGS(*pte);
        flags &= ~PTE_SO;
        flags |= PTE_P;
        *pte = (V2P(new_va) | flags) ;
        mark_swap_slot_free(blockno);

        //! This was changed
        myproc() -> rss += PGSIZE;
        return;
    }

    panic("failed while swapping in page!");
}
