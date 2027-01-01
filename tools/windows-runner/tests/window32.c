// Hidden window. Catch an x64 MSG write past the end of an i386 buffer.
#include <windows.h>
static volatile DWORD created, dispatched;
static LRESULT CALLBACK receive(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_CREATE) {
        CREATESTRUCTW *cs = (void *)lp;
        if (cs && cs->cx == 320 && cs->cy == 240 && (uintptr_t)cs->lpCreateParams == 42)
            created = 1;
    }
    if (msg == WM_SIZE) dispatched++;
    return DefWindowProcW(w, msg, wp, lp);
}
void start(void)
{
    static WNDCLASSW wc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpfnWndProc = receive;
    wc.lpszClassName = L"Guest32Check";
    if (!wc.hInstance || !RegisterClassW(&wc)) ExitProcess(1);
    HWND w = CreateWindowExW(0,wc.lpszClassName,L"Test",WS_POPUP,0,0,320,240,
                             NULL,NULL,wc.hInstance,(void *)42);
    if (!w || !created) ExitProcess(2);
    struct { MSG msg; DWORD guard[5]; } slot;
    for (int i = 0; i < 5; ++i) slot.guard[i] = 0x12345678;
    PostQuitMessage(17);
    for (int i = 0; i < 100; ++i) {
        if (!PeekMessageW(&slot.msg,NULL,0,0,PM_REMOVE)) continue;
        for (int j = 0; j < 5; ++j) if (slot.guard[j] != 0x12345678) ExitProcess(3);
        if (slot.msg.message == WM_QUIT)
            ExitProcess(slot.msg.wParam == 17 && dispatched ? 0 : 4);
        TranslateMessage(&slot.msg);
        DispatchMessageW(&slot.msg);
    }
    ExitProcess(5);
}
