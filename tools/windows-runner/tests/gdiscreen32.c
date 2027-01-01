// Visual fixture for the CPU drawing path. No DXVK DLL required.
#include "window.h"

void start(void)
{
    HWND w=open_window();
    HDC out=GetDC(w),src=CreateCompatibleDC(out);
    RECT bounds;
    if (!out || !src || !GetClientRect(w,&bounds)) ExitProcess(3);
    static BITMAPINFO info;
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=2;
    info.bmiHeader.biHeight=-2;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    DWORD *p;
    HBITMAP b=CreateDIBSection(out,&info,DIB_RGB_COLORS,(void **)&p,NULL,0);
    if (!b || !p) ExitProcess(4);
    HGDIOBJ old=SelectObject(src,b);
    if (!old || !SetStretchBltMode(out,COLORONCOLOR)) ExitProcess(5);
    p[0]=0xff0000; p[1]=0x00ff00;
    p[2]=0x0000ff; p[3]=0xffffff;
    for (int i=0;i<180;i++) {
        if (!pump()) ExitProcess(6);
        if (!(i%30) && !StretchBlt(out,0,0,bounds.right,bounds.bottom,
                src,0,0,2,2,SRCCOPY)) ExitProcess(7);
    }
    SelectObject(src,old);
    if (!DeleteObject(b) || !DeleteDC(src) || !ReleaseDC(w,out)) ExitProcess(8);
    ExitProcess(0);
}
