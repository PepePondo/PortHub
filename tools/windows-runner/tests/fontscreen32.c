// Visual test of the actual Android font backend and GDI display layer.
#include "window.h"

void start(void)
{
    HWND w=open_window();
    HDC dc=GetDC(w);
    RECT box;
    static LOGFONTW lf;
    lf.lfHeight=-40;
    lf.lfWeight=FW_BOLD;
    HFONT font=CreateFontIndirectW(&lf);
    if (!dc || !font || !GetClientRect(w,&box)) ExitProcess(3);
    HGDIOBJ old=SelectObject(dc,font);
    SetBkColor(dc,RGB(16,16,32));
    SetTextColor(dc,RGB(255,255,255));
    SetBkMode(dc,TRANSPARENT);
    if (!old || !ExtTextOutW(dc,0,0,ETO_OPAQUE,&box,NULL,0,NULL) ||
        !DrawTextW(dc,L"PortHub 32",-1,&box,DT_SINGLELINE|DT_CENTER|DT_VCENTER)) ExitProcess(4);
    if (SelectObject(dc,old)!=font || !DeleteObject(font) || !ReleaseDC(w,dc)) ExitProcess(5);
    for (int i=0;i<180;i++) if (!pump()) ExitProcess(6);
    ExitProcess(0);
}
