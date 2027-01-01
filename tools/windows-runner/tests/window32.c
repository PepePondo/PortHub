// Hidden window. Catch an x64 MSG write past the end of an i386 buffer.
#ifndef TEST_ansi
#define UNICODE
#endif
#include <windows.h>
static volatile DWORD created, dispatched;
static LRESULT CALLBACK receive(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_CREATE) {
        CREATESTRUCT *cs = (void *)lp;
        if (cs && cs->cx == 320 && cs->cy == 240 && (uintptr_t)cs->lpCreateParams == 42)
            created = 1;
    }
    if (msg == WM_APP) return wp + lp;
    if (msg == WM_APP + 1) dispatched |= 2;
    if (msg == WM_SIZE) dispatched |= 1;
    return DefWindowProc(w, msg, wp, lp);
}
void start(void)
{
#ifdef TEST_ansi
    static WNDCLASSEXA wc;
    wc.cbSize = sizeof wc;
#else
    static WNDCLASSW wc;
#endif
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpfnWndProc = receive;
    wc.lpszClassName = TEXT("Guest32Check");
#ifdef TEST_ansi
    if (!wc.hInstance || !RegisterClassExA(&wc)) ExitProcess(1);
#else
    if (!wc.hInstance || !RegisterClassW(&wc)) ExitProcess(1);
#endif
    HWND w = CreateWindowEx(0,wc.lpszClassName,TEXT("Test"),WS_POPUP,17,23,320,240,
                             NULL,NULL,wc.hInstance,(void *)42);
    if (!w || !created) ExitProcess(2);
    RECT r;
    if (!GetClientRect(w,&r) || r.left || r.top || r.right != 320 || r.bottom != 240) ExitProcess(6);
    if (!GetWindowRect(w,&r) || r.right-r.left != 320 || r.bottom-r.top != 240) ExitProcess(7);
    if (SendMessage(w, WM_APP, 10, 32) != 42 || !PostMessage(w, WM_APP+1, 0, 0)) ExitProcess(8);
    struct { MSG msg; DWORD guard[5]; } slot;
    for (int i = 0; i < 5; ++i) slot.guard[i] = 0x12345678;
    PostQuitMessage(17);
    for (int i = 0; i < 100; ++i) {
        if (!PeekMessage(&slot.msg,NULL,0,0,PM_REMOVE)) continue;
        for (int j = 0; j < 5; ++j) if (slot.guard[j] != 0x12345678) ExitProcess(3);
        if (slot.msg.message == WM_QUIT)
            ExitProcess(slot.msg.wParam == 17 && dispatched == 3 ? 0 : 4);
        TranslateMessage(&slot.msg);
        DispatchMessage(&slot.msg);
    }
    ExitProcess(5);
}
