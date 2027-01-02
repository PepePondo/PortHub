#pragma once
#include <windows.h>

static LRESULT CALLBACK window_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(w, msg, wp, lp);
}

static HWND open_window(void)
{
    static WNDCLASSW cls;
    cls.hInstance = GetModuleHandleW(NULL);
    cls.lpfnWndProc = window_proc;
    cls.lpszClassName = L"PortHubTest";
    if (!RegisterClassW(&cls)) ExitProcess(1);
    HWND w = CreateWindowExW(0, cls.lpszClassName, L"PortHub i386", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 640, 480, NULL, NULL, cls.hInstance, NULL);
    if (!w) ExitProcess(2);
    return w;
}

static int pump(void)
{
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) return 0;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    Sleep(16);
    return 1;
}
