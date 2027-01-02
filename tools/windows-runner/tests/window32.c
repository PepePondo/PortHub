// Hidden window. Catch an x64 MSG write past the end of an i386 buffer.
#ifndef TEST_ansi
#define UNICODE
#endif
#include <windows.h>
static int __cdecl label(char *buf,const char *format,...)
{
    va_list args;
    va_start(args,format);
    int n=wvsprintfA(buf,format,args);
    va_end(args);
    return n;
}
static volatile DWORD created, dispatched, destroyed, command;
static LRESULT CALLBACK receive(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_CREATE) {
        CREATESTRUCT *cs = (void *)lp;
        if (cs && cs->cx == 320 && cs->cy == 240 && (uintptr_t)cs->lpCreateParams == 42)
            created = 1;
    }
    if (msg==WM_COMMAND && wp==0x1002a && !lp) command++;
    if (msg == WM_DESTROY) destroyed++;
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
    static BYTE snapshot[257],keys[256];
    snapshot[256]=0xaa;
    if (!GetKeyboardState(snapshot) || snapshot[256]!=0xaa) ExitProcess(44);
    WORD ch=0;
    HKL layout=GetKeyboardLayout(0);
    if (MapVirtualKeyExA('A',MAPVK_VK_TO_VSC,layout)!=0x1e ||
        MapVirtualKeyW(0x1e,MAPVK_VSC_TO_VK)!='A' ||
        MapVirtualKeyA(0xe01d,MAPVK_VSC_TO_VK_EX)!=VK_RCONTROL) ExitProcess(45);
    if (!layout || ToAsciiEx('A',0x1e,keys,&ch,0,layout)!=1 || (ch&255)!='a') ExitProcess(42);
    keys[VK_SHIFT]=128;
    if (ToAscii('A',0x1e,keys,&ch,0)!=1 || (ch&255)!='A') ExitProcess(43);
    RECT bounds;
    if (!GetClipCursor(&bounds) || bounds.left>bounds.right) ExitProcess(46);
#ifdef TEST_GUEST_CLIP
    RECT limit={3,4,20,30};
    POINT pos;
    if (!ClipCursor(&limit) || !SetCursorPos(100,0) || !GetCursorPos(&pos) ||
        pos.x!=19 || pos.y!=4 || !ClipCursor(NULL)) ExitProcess(47);
#endif
    char sample[32];
    if (label(sample,"%s-%03u","Test",7)!=8 || sample[5]!='0' || sample[7]!='7' ||
        sample[8]) ExitProcess(41);
    wc.style=CS_HREDRAW;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpfnWndProc = receive;
    wc.lpszClassName = TEXT("Guest32Check");
#ifdef TEST_ansi
    if (!wc.hInstance || !RegisterClassExA(&wc)) ExitProcess(1);
#else
    if (!wc.hInstance || !RegisterClassW(&wc)) ExitProcess(1);
#endif
    struct { WNDCLASSEX value; DWORD guard; } info={0};
    info.value.cbSize=sizeof info.value;
    info.guard=0xfeedbeef;
    if (!GetClassInfoEx(wc.hInstance,wc.lpszClassName,&info.value) ||
        info.value.cbSize!=48 || info.value.style!=wc.style ||
        info.value.lpfnWndProc!=receive || info.guard!=0xfeedbeef) ExitProcess(40);
    HWND w = CreateWindowEx(0,wc.lpszClassName,TEXT("Test"),WS_POPUP,17,23,320,240,
                             NULL,NULL,wc.hInstance,(void *)42);
    if (!w || !created) ExitProcess(2);
#ifdef TEST_ansi
    char text[20];
#else
    WCHAR text[20];
#endif
    if (GetClassName(w,text,20)!=12 || text[0]!='G' ||
        GetWindowText(w,text,20)!=4 || text[0]!='T' || !SetWindowText(w,TEXT("Changed")) ||
        GetWindowText(w,text,4)!=3 || text[2]!='a' || text[3]) ExitProcess(19);
    if (!IsWindowEnabled(w) || EnableWindow(w,FALSE) || IsWindowEnabled(w) ||
        !EnableWindow(w,TRUE) || !IsWindowEnabled(w)) ExitProcess(20);
    if (SetWindowLong(w,GWL_USERDATA,456) || GetWindowLong(w,GWL_USERDATA)!=456 ||
        CallWindowProc(receive,w,WM_APP,31,11)!=42) ExitProcess(21);
    DWORD pid=0;
    if (GetWindowThreadProcessId(w,&pid)!=GetCurrentThreadId() || pid!=GetCurrentProcessId() ||
        GetClassLong(w,GCL_STYLE)!=CS_HREDRAW || !(GetWindowLong(w,GWL_STYLE)&WS_POPUP) ||
        IsIconic(w) || GetWindow(w,GW_CHILD) || UnregisterClass(wc.lpszClassName,wc.hInstance))
        ExitProcess(13);
    struct { PAINTSTRUCT paint; DWORD guard; } ps;
    ps.guard=0xabcde123;
    if (!BeginPaint(w,&ps.paint) || !ps.paint.hdc || !EndPaint(w,&ps.paint) ||
        ps.guard!=0xabcde123) ExitProcess(14);
    RECT r;
    if (!GetClientRect(w,&r) || r.left || r.top || r.right != 320 || r.bottom != 240) ExitProcess(6);
    if (!GetWindowRect(w,&r) || r.right-r.left != 320 || r.bottom-r.top != 240) ExitProcess(7);
    if (SendMessage(w, WM_APP, 10, 32) != 42 || !PostMessage(w, WM_APP+1, 0, 0)) ExitProcess(8);
    POINT pt={3,5};
    if (!ClientToScreen(w,&pt) || !ScreenToClient(w,&pt) || pt.x!=3 || pt.y!=5) ExitProcess(9);
    RECT mapped,client;
    if (!MoveWindow(w,2,4,200,100,FALSE) || !GetClientRect(w,&client) ||
        client.right!=200 || client.bottom!=100) ExitProcess(49);
    if (!SetWindowPos(w,NULL,-8,40,160,120,SWP_NOACTIVATE|SWP_NOZORDER) ||
        !GetClientRect(w,&client) || client.right!=160 || client.bottom!=120 ||
        !CopyRect(&mapped,&client) || !EqualRect(&mapped,&client)) ExitProcess(16);
    if ((DWORD)MapWindowPoints(w,NULL,(POINT *)&mapped,2)!=MAKELONG(-8,40) ||
        !GetWindowRect(w,&r) || !EqualRect(&mapped,&r) ||
        !PtInRect(&r,(POINT){-8,40}) || PtInRect(&r,(POINT){152,40})) ExitProcess(17);
    if (!MapWindowPoints(NULL,w,(POINT *)&mapped,2) || !EqualRect(&mapped,&client) ||
        !SetRectEmpty(&mapped) || mapped.left || mapped.top || mapped.right || mapped.bottom ||
        !SetWindowPos(w,NULL,0,0,320,240,SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER) ||
        !GetWindowRect(w,&r) || r.left!=-8 || r.top!=40 || r.right!=312) ExitProcess(18);
    HDC dc=GetDC(w);
    struct { PIXELFORMATDESCRIPTOR fmt; DWORD guard; } pixel={0};
    pixel.guard=123;
    if (!DescribePixelFormat(dc,1,0,NULL) ||
        !DescribePixelFormat(dc,1,sizeof pixel.fmt,&pixel.fmt) ||
        pixel.fmt.nSize!=40 || pixel.fmt.nVersion!=1 || pixel.guard!=123) ExitProcess(50);
    PIXELFORMATDESCRIPTOR want={sizeof want,1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_GDI};
    int format=ChoosePixelFormat(dc,&want);
    if (!format || !SetPixelFormat(dc,format,&want) || GetPixelFormat(dc)!=format) ExitProcess(51);
    if (!dc || !GetDeviceCaps(dc,HORZRES) || !ReleaseDC(w,dc) || !GetSystemMetrics(SM_CXSCREEN)) ExitProcess(10);
    if (!IsWindow(w) || ShowWindow(w,SW_HIDE) || IsWindowVisible(w)) ExitProcess(11);
    struct { MSG msg; DWORD guard[5]; } slot;
    for (int i = 0; i < 5; ++i) slot.guard[i] = 0x12345678;
    if (!InvalidateRect(w,NULL,FALSE) || !ValidateRect(w,NULL) || !UpdateWindow(w)) ExitProcess(22);
    if (!PostMessage(w,WM_APP+2,73,42) ||
        !PeekMessage(&slot.msg,w,WM_APP+2,WM_APP+2,PM_NOREMOVE) ||
        GetMessage(&slot.msg,w,WM_APP+2,WM_APP+2)!=1 ||
        slot.msg.message!=WM_APP+2 || slot.msg.wParam!=73 || slot.msg.lParam!=42 ||
        slot.msg.time!=(DWORD)GetMessageTime()) ExitProcess(23);
    SCROLLINFO si={sizeof si,SIF_RANGE|SIF_PAGE|SIF_POS,-10,90,11,100};
    if (SetScrollInfo(w,SB_VERT,&si,FALSE)!=80 || SetScrollPos(w,SB_VERT,-40,FALSE)!=80 ||
        GetScrollPos(w,SB_VERT)!=-10 || !SetScrollRange(w,SB_HORZ,3,44,FALSE)) ExitProcess(24);
    int low,high;
    si.fMask=SIF_POS;
    si.nMax=777;
    if (!GetScrollInfo(w,SB_VERT,&si) || si.nMax!=777 || si.nPos!=-10 ||
        !GetScrollRange(w,SB_HORZ,&low,&high) || low!=3 || high!=44 ||
        !ShowScrollBar(w,SB_BOTH,FALSE)) ExitProcess(25);
    WNDCLASSA klass;
    if (FindWindowA("Guest32Check","Changed")!=w || FindWindowW(L"Guest32Check",L"Missing") ||
        !GetClassInfoA(wc.hInstance,"Guest32Check",&klass) || klass.style!=wc.style) ExitProcess(26);
    if (!SetPropA(w,"GuestProperty",(HANDLE)42) || GetPropW(w,L"GuestProperty")!=(HANDLE)42 ||
        RemovePropA(w,"GuestProperty")!=(HANDLE)42 || GetPropA(w,"GuestProperty")) ExitProcess(27);
    UINT custom=RegisterWindowMessageA("PortHubWindow32Test");
    if (custom<0xc000 || custom!=RegisterWindowMessageW(L"PortHubWindow32Test")) ExitProcess(28);
    HDWP batch=BeginDeferWindowPos(2);
    UINT flags=SWP_NOZORDER|SWP_NOACTIVATE;
    if (!batch || !(batch=DeferWindowPos(batch,w,NULL,21,32,0,0,flags|SWP_NOSIZE)) ||
        !(batch=DeferWindowPos(batch,w,NULL,0,0,160,120,flags|SWP_NOMOVE)) ||
        !GetWindowRect(w,&r) || r.left==21 || !EndDeferWindowPos(batch) ||
        !GetWindowRect(w,&r) || r.left!=-8 || r.top!=40 || r.right!=152 || r.bottom!=160) ExitProcess(29);
    batch=BeginDeferWindowPos(1);
    if (!batch || !(batch=DeferWindowPos(batch,w,NULL,21,32,0,0,flags|SWP_NOSIZE)) ||
        !EndDeferWindowPos(batch) || !GetWindowRect(w,&r) || r.left!=21 || r.bottom!=152) ExitProcess(29);
    HWND desktop=GetDesktopWindow();
    if (!desktop || !IsWindow(desktop) || !GetClientRect(desktop,&r) || r.right<=0 ||
        r.bottom<=0 || GetParent(w) || IsChild(w,w) || GetLastActivePopup(w)!=w) ExitProcess(30);
    SetCapture(w);
    if (GetCapture()!=w || !ReleaseCapture() || GetCapture()) ExitProcess(31);
    SetFocus(w);
    if (GetFocus()!=w || SetFocus(NULL)!=w || GetFocus()) ExitProcess(32);
    RECT work;
    DWORD marks=GetMenuCheckMarkDimensions();
    if (!SystemParametersInfoA(SPI_GETWORKAREA,0,&work,0) || work.right<=work.left ||
        work.bottom<=work.top || !LOWORD(marks) || !HIWORD(marks) ||
        !AdjustWindowRectEx(&work,WS_POPUP,FALSE,0)) ExitProcess(33);
    HACCEL table=LoadAcceleratorsA(wc.hInstance,MAKEINTRESOURCEA(103));
    MSG key={w,WM_KEYDOWN,VK_F1};
    if (!table || !TranslateAcceleratorA(w,table,&key) || command!=1) ExitProcess(34);
    if (!ShowOwnedPopups(w,FALSE) || !ShowOwnedPopups(w,TRUE)) ExitProcess(35);
    PostQuitMessage(17);
    if (!WaitMessage()) ExitProcess(48);
    for (int i = 0; i < 100; ++i) {
        if (!PeekMessage(&slot.msg,NULL,0,0,PM_REMOVE)) continue;
        for (int j = 0; j < 5; ++j) if (slot.guard[j] != 0x12345678) ExitProcess(3);
        if (slot.msg.message == WM_QUIT) {
            if (!DestroyWindow(w) || !destroyed || IsWindow(w)) ExitProcess(12);
            if (!UnregisterClass(wc.lpszClassName,wc.hInstance)) ExitProcess(15);
            ExitProcess(slot.msg.wParam == 17 && dispatched == 3 ? 0 : 4);
        }
        TranslateMessage(&slot.msg);
        DispatchMessage(&slot.msg);
    }
    ExitProcess(5);
}
