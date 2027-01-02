// Old MSVC x86 exception frames. The registration points to Next, Handler,
// then either a scope table and try level (SEH3) or the C++ unwind state.
// Funclets use the original function's EBP, not the callback stack frame.
static int eh_read32(word address,unsigned bytes)
{
    return address && !guest32_memory("IsBadReadPtr",(word[]){address,bytes});
}

static int eh_entry32(word table,word index,unsigned stride,word *entry)
{
    if (!table || index>=4096 || index>(UINT32_MAX-table)/stride) return 0;
    word p=table+index*stride;
    if (!eh_read32(p,stride)) return 0;
    memcpy(entry,(void *)(uintptr_t)p,stride);
    return entry[0]==UINT32_MAX || entry[0]<index;
}

static int eh_call32(word fn,word bp)
{
    x64emu_t *emu=bx_current_emu();
    if (!fn || !(getProtection(fn)&PROT_EXEC)) return 0;
    word saved=R_EBP;
    R_EBP=bp;
    word result=guest32_handler(fn,(word[]){0},0);
    R_EBP=saved;
    return (int32_t)result;
}

static int cleanup32(word *state,word table,word target,word bp,int cpp)
{
    while (*state!=target) {
        word entry[3];
        if (!eh_entry32(table,*state,cpp ? 8 : 12,entry)) return 0;
        *state=entry[0]; // advance before invoking a potentially throwing cleanup
        word fn=cpp ? entry[1] : entry[1] ? 0 : entry[2];
        if (fn) {
            if (!(getProtection(fn)&PROT_EXEC)) return 0;
            eh_call32(fn,bp);
            if (transferring32()) return 0;
        }
    }
    return 1;
}

uint32_t guest32_frames(const char *op,const uint32_t *a)
{
    x64emu_t *emu=bx_current_emu();
    word frame=a[1],low=LOW(stack),high=low+STACK_SIZE;
    if (!eh_read32(a[0],80) || frame<low+8 || frame>high-16 || (frame&3)) return 1;
    word *record=(void *)(uintptr_t)a[0],*f=(void *)(uintptr_t)frame;
    int unwind=record[1]&(UNWINDING|EXIT_UNWIND);
    if (op[1]=='_') {
        // The compiler thunk passes FuncInfo in EAX. Only absolute, old
        // i386 unwind maps are supported. Continue searching for typed catches.
        word address=R_EAX,info[3];
        if (!eh_read32(address,sizeof info)) return 1;
        memcpy(info,(void *)(uintptr_t)address,sizeof info);
        word magic=info[0]&0x1fffffff;
        if (magic<0x19930520 || magic>0x19930522 || info[1]>4096) return 1;
        if (unwind && f[2]<info[1]) cleanup32(f+2,info[2],UINT32_MAX,frame+12,1);
        return 1;
    }
    word table=f[2],bp=frame+16;
    if (unwind) {
        cleanup32(f+3,table,UINT32_MAX,bp,0);
        return 1;
    }
    if (!eh_read32(a[2],716)) return 1;
    word *context=(void *)(uintptr_t)a[2];
    word *pair=(void *)(uintptr_t)(R_ESP-16);
    if (R_ESP<low+128) return 1;
    pair[0]=a[0]; pair[1]=a[2];
    word old=f[-1];
    f[-1]=LOW(pair);
    // Reserve the EXCEPTION_POINTERS pair across nested callbacks.
    word sp=R_ESP;
    R_RSP=LOW(pair);
    int disposition=1;
    for (word index=f[3];index!=UINT32_MAX;) {
        word entry[3];
        if (!eh_entry32(table,index,12,entry)) break;
        int filter=entry[1] ? eh_call32(entry[1],bp) : 0;
        if (transferring32()) break;
        if (filter<0) { disposition=0; break; }
        if (filter>0) {
            word *head=(word *)emu->segs_offs[_FS];
            if (!current_scope->outer || f[-2]<low || f[-2]>frame ||
                !(getProtection(entry[2])&PROT_EXEC) || !reachable(*head,frame,low,high)) break;
            exception32 *e=capture32(emu,context[46],context[49]);
            memcpy(e->record,record,80);
            e->record[1]|=UNWINDING;
            if (walk_frames(e,head,low,high,1,frame) || transferring32() ||
                !cleanup32(f+3,table,index,bp,0)) break;
            f[3]=entry[0];
            restore32(emu,context);
            R_RBP=bp;
            R_RSP=f[-2];
            R_RIP=entry[2];
            transfer32(emu,frame);
            if (!transferring32()) bad_jump32();
            return 1;
        }
        index=entry[0];
    }
    f[-1]=old;
    R_RSP=sp;
    return disposition;
}
