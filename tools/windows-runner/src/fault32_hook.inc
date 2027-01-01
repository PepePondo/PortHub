// Included inside Box64's signal handler after its block invalidation and
// page retry logic. Only hand off faults during an active PE32 instruction.
if (sig==X64_SIGSEGV && (info->si_code==SEGV_MAPERR || info->si_code==SEGV_ACCERR)
    && !Locks && emu && R_CS==0x23 && (uintptr_t)addr<=UINT32_MAX && (!db || db->is32bits)) {
    extern int guest32_can_land(x64emu_t *,int);
    extern _Noreturn void guest32_land(uint32_t,uint32_t);
    uintptr_t ip32=db ? x64pc : emu->old_ip;
    if (guest32_can_land(emu,db!=NULL) && ip32<=UINT32_MAX &&
        ((getProtection(ip32)&PROT_EXEC) || (!db && ip32==(uintptr_t)addr))) {
        int op32=ip32==(uintptr_t)addr ? 8 : -1;
        // Linux supplies WnR in bit 6 of the ARM64 data abort syndrome.
        unsigned char *cursor=p->uc_mcontext.__reserved;
        size_t left=sizeof p->uc_mcontext.__reserved;
        while (op32<0 && left>=sizeof(struct _aarch64_ctx)) {
            struct _aarch64_ctx *h=(void *)cursor;
            if (h->size<sizeof *h || h->size>left) break;
            if (h->magic==ESR_MAGIC && h->size>=sizeof(struct esr_context)) {
                uint64_t esr=((struct esr_context *)h)->esr;
                if ((esr>>26)==0x24) op32=(esr>>6)&1;
            }
            left-=h->size;
            cursor+=h->size;
        }
        if (op32<0) op32=!!write_opcode(ip32,(uintptr_t)pc,1);
        if (db) {
            copyUCTXreg2Emu(emu,p,ip32);
            adjustregs(emu,pc);
            if (db->arch_size) ARCH_ADJUST(db,emu,p,ip32);
            dynablock_leave_runtime(db);
        }
        R_RIP=ip32;
        cancel_deferred_signal_processing(emu);
        guest32_land(op32,(uintptr_t)addr);
    }
}
