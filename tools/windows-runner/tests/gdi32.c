#include <windows.h>
#include <stdint.h>
#ifdef HOST_GDI
#include <assert.h>
extern uint32_t guest32_gdi(const char *,const uint32_t *);
static unsigned mappings;
void *guest32_low(uint32_t hint,size_t n)
{
    void *p=VirtualAlloc(NULL,n,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if (p) ++mappings;
    return p;
}
void guest32_unmap(void *p,size_t n)
{
    assert(VirtualFree(p,0,MEM_RELEASE));
    --mappings;
}
uint32_t user32_guest(const char *n,const uint32_t *a) { return a[0]==0x4100 ? 32 : 0; }
#define G(n,...) guest32_gdi(#n,(uint32_t[]){__VA_ARGS__})
#define P(x) ((uintptr_t)(x))
#define CreateCompatibleDC(d) ((HDC)G(CreateCompatibleDC,P(d)))
#define CreateCompatibleBitmap(d,w,h) ((HBITMAP)G(CreateCompatibleBitmap,P(d),w,h))
#define CreateDIBSection(d,i,u,b,s,o) ((HBITMAP)G(CreateDIBSection,P(d),P(i),u,P(b),P(s),o))
#define SelectObject(d,b) ((HGDIOBJ)G(SelectObject,P(d),P(b)))
#define SetPixel(d,x,y,c) G(SetPixel,P(d),x,y,c)
#define GetPixel(d,x,y) G(GetPixel,P(d),x,y)
#define GetDIBits(d,b,s,n,p,i,u) G(GetDIBits,P(d),P(b),s,n,P(p),P(i),u)
#define SetStretchBltMode(d,m) G(SetStretchBltMode,P(d),m)
#define DeleteObject(b) G(DeleteObject,P(b))
#define StretchBlt(d,x,y,w,h,s,u,v,m,n,r) G(StretchBlt,P(d),x,y,w,h,P(s),u,v,m,n,r)
#define DeleteDC(d) G(DeleteDC,P(d))
int main(void)
{
    HDC screen=(HDC)0x4100;
#else
void start(void)
{
    HDC screen=GetDC(NULL);
#endif
    HDC dc=CreateCompatibleDC(screen);
    HBITMAP other=CreateCompatibleBitmap(screen,6,4);
    if (!screen || !dc || !other) ExitProcess(1);
    static BITMAPINFO info;
    info.bmiHeader.biSize=40;
    info.bmiHeader.biWidth=3;
    info.bmiHeader.biHeight=-2;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=24;
    struct { void *bits; DWORD guard; } out={NULL,0xbadf00d};
    HBITMAP dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&out.bits,NULL,0);
    if (!dib || !out.bits || out.guard!=0xbadf00d) ExitProcess(2);
    HGDIOBJ original=SelectObject(dc,dib);
    if (!original || !SetStretchBltMode(dc,COLORONCOLOR)) ExitProcess(3);
    if (SetPixel(dc,1,1,RGB(10,20,30))!=RGB(10,20,30) ||
        GetPixel(dc,1,1)!=RGB(10,20,30) || GetPixel(dc,-1,0)!=CLR_INVALID) ExitProcess(4);
    BYTE *raw=out.bits;
    if (raw[15]!=30 || raw[16]!=20 || raw[17]!=10) ExitProcess(5);
    raw[0]=60; raw[1]=50; raw[2]=40;
    if (GetPixel(dc,0,0)!=RGB(40,50,60)) ExitProcess(6);
    HDC dest=CreateCompatibleDC(screen);
    HGDIOBJ old=SelectObject(dest,other);
    if (!dest || !old || !SetStretchBltMode(dest,COLORONCOLOR)) ExitProcess(10);
    if (!StretchBlt(dest,0,0,6,4,dc,0,0,3,2,SRCCOPY) ||
        GetPixel(dest,1,1)!=RGB(40,50,60) || GetPixel(dest,3,3)!=RGB(10,20,30))
        ExitProcess(11);
    if (!StretchBlt(dest,-2,0,6,4,dc,0,0,3,2,SRCCOPY) ||
        GetPixel(dest,0,2)!=RGB(10,20,30)) ExitProcess(12);
    if (SelectObject(dest,old)!=other || !DeleteDC(dest)) ExitProcess(13);
    if (SelectObject(dc,original)!=dib) ExitProcess(7);
    DWORD pixels[7]={0};
    pixels[6]=0x12345678;
    info.bmiHeader.biHeight=2;
    info.bmiHeader.biBitCount=32;
    if (GetDIBits(dc,dib,0,2,pixels,&info,DIB_RGB_COLORS)!=2 ||
        (pixels[1]&0xffffff)!=0x0a141e || (pixels[3]&0xffffff)!=0x28323c ||
        pixels[6]!=0x12345678) ExitProcess(8);
    if (!DeleteObject(dib) || !DeleteObject(other) || !DeleteDC(dc)) ExitProcess(9);
#ifdef HOST_GDI
    assert(!mappings && !DeleteDC(dc) && !DeleteObject(dib));
#else
    ReleaseDC(NULL,screen);
#endif
    ExitProcess(0);
}
