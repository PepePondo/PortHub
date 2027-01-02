// Save the MSVC i386 _JUMP_BUFFER layout, not a host sigjmp_buf.
// A longjmp may leave a nested guest callback. Use the same scope transfer
// as RtlUnwind so native frames can release their locks first.
static void bad_jump32(void)
{
    fprintf(stderr,"[i386] invalid CRT jump buffer or unwind target\n");
    _exit(14);
}

uint32_t guest32_jump(const char *op,const uint32_t *a)
{
    x64emu_t *emu=bx_current_emu();
    word low=LOW(stack),high=low+STACK_SIZE,sp=R_ESP;
    word *head=(word *)emu->segs_offs[_FS];
    word *b=(void *)(uintptr_t)a[0];
    if (!b) bad_jump32();
    if (*op=='_') {
        word count=a[1];
        if (count>8 || high-sp<12+count*4) bad_jump32();
        const word *extra=(void *)(uintptr_t)(sp+12);
        word saved[16]={R_EBP,R_EBX,R_EDI,R_ESI,sp,*(word *)(uintptr_t)sp,
            *head,UINT32_MAX,0x56433230,0};
        if (count) saved[9]=extra[0];
        if (count>1) saved[7]=extra[1];
        else if (*head>=low && *head<=high-16) saved[7]=((word *)(uintptr_t)*head)[3];
        if (count>2) memcpy(saved+10,extra+2,(count-2)*4);
        memcpy(b,saved,sizeof saved);
        return 0;
    }
    word saved[16];
    memcpy(saved,b,sizeof saved);
    // The saved ESP includes the return address, two fixed arguments
    // and up to eight extra DWORDs. A later cdecl call may use fewer.
    if (saved[8]!=0x56433230 || saved[4]<low || saved[4]>high-4 ||
        (saved[4]<sp && sp-saved[4]>11*sizeof(word)) ||
        !saved[5] || !reachable(*head,saved[6],low,high)) bad_jump32();
    if (*head!=saved[6]) {
        exception32 *e=capture32(emu,*(word *)(uintptr_t)sp,sp+4);
        e->record[0]=0x80000026; // STATUS_LONGJUMP
        e->record[1]=UNWINDING;
        e->record[4]=1;
        e->record[5]=a[0];
        int result=walk_frames(e,head,low,high,1,saved[6]);
        if (transferring32()) return 0;
        if (result) bad_jump32();
        R_RSP=sp;
    }
    if (saved[9]) {
        guest32_handler(saved[9],a,1);
        if (transferring32()) return 0;
    }
    R_RBP=saved[0]; R_RBX=saved[1]; R_RDI=saved[2]; R_RSI=saved[3];
    R_RAX=a[1] ? a[1] : 1;
    uintptr_t bridge=R_RIP;
    R_RSP=saved[4]+4;
    R_RIP=saved[5];
    transfer32(emu,saved[4]);
    if (!transferring32()) {
        // The bridge executes a cdecl ret after the native handler.
        R_RIP=bridge;
        R_RSP=saved[4];
        *(word *)(uintptr_t)saved[4]=saved[5];
    }
    return R_EAX;
}
