// A program that catches an error and carries on, as __try/__except and C++ catch do.
#include <windows.h>
#ifndef ROUNDS
#define ROUNDS 1000
#endif
__asm__(
".text\n.globl _try_once\n_try_once:\n"
" pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"
" pushl $_on_error\n pushl %fs:0\n movl %esp,%fs:0\n"
#ifdef CATCH_WINDOW
" call _send_nested\n"
#else
" pushl $0\n pushl $0\n pushl $0\n pushl $0xe0421002\n call _RaiseException@16\n"
#endif
" movl $1,%eax\n jmp 9f\n"
"_landed:\n movl $42,%eax\n"
"9: popl %fs:0\n addl $4,%esp\n popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n ret\n"
"_on_error:\n movl 4(%esp),%eax\n testl $6,4(%eax)\n jnz 8f\n"
" pushl %ebp\n movl %esp,%ebp\n pushl $0\n pushl %eax\n pushl $7f\n pushl 12(%ebp)\n call _RtlUnwind@16\n"
"7: movl 12(%ebp),%esp\n jmp _landed\n"
"8: movl $1,%eax\n ret\n");
extern DWORD try_once(void);
#ifdef CATCH_WINDOW
// Exercise the nonlocal catch through four nested synchronous window calls.
static HWND window;
static volatile unsigned throws;
void send_nested(void) { SendMessageW(window,WM_APP,3,0); }

static LRESULT CALLBACK dispatch(HWND h,UINT msg,WPARAM n,LPARAM param)
{
    if (msg==WM_APP) {
        if (n) return SendMessageW(h,msg,n-1,0);
        ++throws;
        RaiseException(0xe0421003,0,0,NULL);
    }
    if (msg==WM_APP+1) return 7;
    return DefWindowProcW(h,msg,n,param);
}

void start(void)
{
    WNDCLASSW c={0};
    c.lpfnWndProc=dispatch;
    c.hInstance=GetModuleHandleW(NULL);
    c.lpszClassName=L"catchwnd";
    if (!RegisterClassW(&c)) ExitProcess(5);
    window=CreateWindowExW(0,c.lpszClassName,L"test",WS_OVERLAPPEDWINDOW,
        0,0,64,64,NULL,NULL,c.hInstance,NULL);
    if (!window) ExitProcess(5);
    for (int i=0;i<ROUNDS;i++) {
        if (try_once()!=42) ExitProcess(2);
        if (SendMessageW(window,WM_APP+1,0,0)!=7) ExitProcess(3);
    }
    ExitProcess(throws==ROUNDS ? 0 : 4);
}
#else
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
#endif
