// An absent import has no known argument layout. Never guess how to
// return from it. Keep optional imports callable only as diagnostic stops.
typedef struct {
    onebridge_t *gate;
    char symbol[320];
} missing32;
static missing32 missing[2048];
static unsigned missing_count;

static void stop_missing(void *context,void *opaque)
{
    x64emu_t *emu=context;
    missing32 *m=opaque;
    uintptr_t sp=R_ESP, lo=(uintptr_t)stack;
    uint32_t caller=0;
    if (stack && sp>=lo && sp<=lo+STACK_SIZE-4)
        memcpy(&caller,(void *)sp,4);
    fprintf(stderr,"[i386] called missing %s, guest return %08x\n",m->symbol,caller);
    log_elapsed(13);
    fflush(stderr);
    _exit(13);
}

uint32_t guest32_missing(const char *dll,const char *name)
{
    // Called during single-threaded mapping or under the DLL loader lock.
    const char *base=dll;
    for (const char *c=dll;*c;c++) if (*c=='/' || *c=='\\') base=c+1;
    char symbol[320];
    int n=snprintf(symbol,sizeof symbol,"%s!%s",base,name);
    if (n<0 || n>=sizeof symbol) return 0;
    for (int j=0;j<n;j++) if ((unsigned char)symbol[j]<32) symbol[j]='?';
    for (unsigned i=0;i<missing_count;i++)
        if (!strcmp(symbol,missing[i].symbol)) return (uintptr_t)missing[i].gate;
    if (missing_count>=sizeof missing/sizeof *missing) return 0;
    missing32 *m=missing+missing_count;
    strcpy(m->symbol,symbol);
    void *bridge=bx_bridge_cb(stop_missing,m,m->symbol);
    if (!bridge) return 0;
    m->gate=guest32_low(0x52000000,page);
    if (!m->gate) return 0;
    memcpy(m->gate,bridge,sizeof *m->gate);
    if (mprotect(m->gate,page,PROT_READ)) return 0;
    guest32_update_internal(m->gate,32);
    bx_register_code(m->gate,page,PROT_READ|PROT_EXEC);
    ++missing_count;
    fprintf(stderr,"[i386] missing import %s\n",symbol);
    return (uintptr_t)m->gate;
}
