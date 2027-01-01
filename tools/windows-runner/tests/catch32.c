// A program that catches an error and carries on, as __try/__except and C++ catch do.
#include <windows.h>
#ifndef ROUNDS
#define ROUNDS 1000
#endif
__asm__(
".text\n.globl _try_once\n_try_once:\n"
" pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"
" pushl $_on_error\n pushl %fs:0\n movl %esp,%fs:0\n"
" pushl $0\n pushl $0\n pushl $0\n pushl $0xe0421002\n call _RaiseException@16\n"
" movl $1,%eax\n jmp 9f\n"
"_landed:\n movl $42,%eax\n"
"9: popl %fs:0\n addl $4,%esp\n popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n ret\n"
"_on_error:\n movl 4(%esp),%eax\n testl $6,4(%eax)\n jnz 8f\n"
" pushl %ebp\n movl %esp,%ebp\n pushl $0\n pushl %eax\n pushl $7f\n pushl 12(%ebp)\n call _RtlUnwind@16\n"
"7: movl 12(%ebp),%esp\n jmp _landed\n"
"8: movl $1,%eax\n ret\n");
extern DWORD try_once(void);
static DWORD WINAPI worker(void *x) { return try_once(); }
void start(void)
{
#ifndef THREAD_ONLY
    for (int i=0;i<ROUNDS;i++) if (try_once()!=42) ExitProcess(2);
#endif
    HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);
    DWORD code=0;
    if (!t || WaitForSingleObject(t,10000)) ExitProcess(3);
    if (!GetExitCodeThread(t,&code) || code!=42) ExitProcess(4);
    ExitProcess(0);
}
