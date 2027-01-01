// Each guest callback needs its own landing point. Never call PE handlers
// while inside the kernel's signal frame or while executing a native shim.
#include <signal.h>
#include <setjmp.h>
typedef struct fault_scope {
    struct fault_scope *outer;
    word entry_sp;
    sigjmp_buf escape;
    x64emu_t *owner;
    volatile sig_atomic_t running,interpreting,operation;
    volatile uint32_t address;
    unsigned depth;
} fault_scope;
static _Thread_local fault_scope *current_scope;

// A catch can leave several callbacks without executing their guest returns.
// Let every native caller finish (including loader unlocks and active-frame
// pops), then resume the saved guest registers in the surviving EmuRun.
static _Thread_local fault_scope *destination;
static _Thread_local unsigned char continuation[offsetof(x64emu_t,context)];

static int transferring32(void) { return destination!=NULL; }

static void transfer32(x64emu_t *emu,word frame)
{
    fault_scope *s=current_scope;
    while (s->outer && frame>=s->entry_sp) s=s->outer;
    if (s==current_scope) return;
    memcpy(continuation,emu,sizeof continuation);
    destination=s;
}

int __real_Run(x64emu_t *,int);
int __wrap_Run(x64emu_t *emu,int step)
{
    fault_scope *s=current_scope;
    if (!s || !s->running || emu!=s->owner || R_CS!=0x23) return __real_Run(emu,step);
    s->interpreting=1;
    int result=__real_Run(emu,step);
    s->interpreting=0;
    return result;
}

int guest32_can_land(x64emu_t *emu,int translated)
{
    fault_scope *s=current_scope;
    return s && s->owner==emu && s->running && (translated || s->interpreting);
}

_Noreturn void guest32_land(uint32_t operation,uint32_t address)
{
    fault_scope *s=current_scope;
    s->running=0;
    s->operation=operation;
    s->address=address;
    siglongjmp(s->escape,1);
}

static void access_violation32(x64emu_t *emu,word operation,word address)
{
    uintptr_t low=(uintptr_t)stack;
    exception32 *e=capture32(emu,R_RIP,R_ESP);
    e->record[0]=0xc0000005;
    e->record[4]=2;
    e->record[5]=operation;
    e->record[6]=address;
    word *c=e->context;
    int handled=dispatch_exception(e,(word *)emu->segs_offs[_FS],low,low+STACK_SIZE);
    if (transferring32()) return;
    if (!handled ||
        c[49]<low || c[49]>low+STACK_SIZE || !(getProtection(c[46])&PROT_EXEC)) {
        fprintf(stderr,"[i386] unhandled access violation op=%u addr=%08x at %08x\n",
                operation,address,e->record[3]);
        _exit(14);
    }
    restore32(emu,c);
    R_RSP=c[49];
    R_RIP=c[46];
}

static void run_guest32(x64emu_t *emu)
{
    fault_scope *outer=current_scope;
    fault_scope scope={.outer=outer,.entry_sp=R_ESP,.owner=emu,.depth=outer ? outer->depth+1 : 1};
    if (scope.depth>32) _exit(14);
    JUMPBUFF *prior=emu->jmpbuf;
    int ready=emu->flags.jmpbuf_ready,need=emu->flags.need_jmpbuf;
    current_scope=&scope;
    if (sigsetjmp(scope.escape,1)) {
        scope.interpreting=0;
        emu->jmpbuf=prior;
        emu->flags.jmpbuf_ready=ready;
        emu->flags.need_jmpbuf=need;
        emu->quit=0;
        access_violation32(emu,scope.operation,scope.address);
    }
    for (;;) {
        if (destination) {
            if (destination!=&scope) break;
            memcpy(emu,continuation,sizeof continuation);
            destination=NULL;
            emu->quit=0;
        }
        emu->jmpbuf=NULL;
        emu->flags.jmpbuf_ready=0;
        scope.running=1;
        EmuRun(emu,translate,0);
        scope.running=0;
        if (!destination) break;
    }
    emu->jmpbuf=prior;
    emu->flags.jmpbuf_ready=ready;
    emu->flags.need_jmpbuf=need;
    current_scope=outer;
}
