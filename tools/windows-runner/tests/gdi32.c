#include <windows.h>
#include <stdint.h>
#ifdef HOST_GDI
#include <assert.h>
extern uint32_t guest32_gdi(const char *,const uint32_t *);
extern void guest32_gdi_context(uint32_t,uint32_t,uint32_t,int);
extern void guest32_gdi_after_present(void);
extern int guest32_gdi_visible(void);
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
#include <string.h>
#include "../src/resource32.inc"
const uint8_t *guest32_resource(uint32_t h,uint32_t type,uint32_t id,uint32_t *length)
{
    const uint8_t *image=(void *)GetModuleHandleW(NULL);
    if (h && h!=(uintptr_t)image) return NULL;
    const IMAGE_NT_HEADERS32 *nt=(void *)(image+((const IMAGE_DOS_HEADER *)image)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_RESOURCE];
    uint32_t size=nt->OptionalHeader.SizeOfImage;
    assert(!resource32(image,size,dir.VirtualAddress,15,type,id,length));
    assert(!resource32(image,size,size-1,dir.Size,type,id,length));
    return resource32(image,size,dir.VirtualAddress,dir.Size,type,id,length);
}
#define GetSysColor(i) G(GetSysColor,i)
#define GetSysColorBrush(i) ((HBRUSH)G(GetSysColorBrush,i))
#define FillRect(d,r,b) G(FillRect,P(d),P(r),P(b))
#define LoadBitmapA(h,i) ((HBITMAP)G(LoadBitmapA,P(h),P(i)))
#define CreateBitmap(w,h,p,b,s) ((HBITMAP)G(CreateBitmap,w,h,p,b,P(s)))
#define LoadStringA(h,i,b,n) G(LoadStringA,P(h),i,P(b),n)
#define LoadStringW(h,i,b,n) G(LoadStringW,P(h),i,P(b),n)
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
extern int guest32_gdi_memory_dc(uint32_t);
#define GetCurrentObject(d,k) ((HGDIOBJ)G(GetCurrentObject,P(d),k))
#define GetObjectA(b,n,p) G(GetObjectA,P(b),n,P(p))
#define GetObjectW(b,n,p) G(GetObjectW,P(b),n,P(p))
// The host adapter uses a deterministic mask to test DC state and layout.
// Android uses real Paint metrics and rasterization in the activity.
int32_t *guest32_raster(const uint16_t *text,int n,int height,int flags,int draw)
{
    int rows=abs(height),width=n*(rows/2);
    int32_t *r=calloc(5+(draw ? rows*width : 0),sizeof *r);
    assert(r);
    r[0]=width; r[1]=rows; r[2]=rows*3/4; r[3]=rows/2; r[4]=rows;
    if (draw==2) for (int i=0;i<n;i++) r[5+i]=rows/2;
    if (draw==1) for (int i=0;i<rows*width;i++) if (i%3) r[i+5]=-1;
    return r;
}
#define CreateFontIndirectA(f) ((HFONT)G(CreateFontIndirectA,P(f)))
#define GetTextMetricsW(d,p) G(GetTextMetricsW,P(d),P(p))
#define GetTextExtentPoint32A(d,s,n,p) G(GetTextExtentPoint32A,P(d),P(s),n,P(p))
#define GetTextExtentPoint32W(d,s,n,p) G(GetTextExtentPoint32W,P(d),P(s),n,P(p))
#define DrawTextA(d,s,n,r,f) G(DrawTextA,P(d),P(s),n,P(r),f)
#define SetBkColor(d,c) G(SetBkColor,P(d),c)
#define SetTextColor(d,c) G(SetTextColor,P(d),c)
#define SetBkMode(d,m) G(SetBkMode,P(d),m)
#define ExtTextOutW(d,x,y,f,r,s,n,a) G(ExtTextOutW,P(d),x,y,f,P(r),P(s),n,P(a))
#define TextOutA(d,x,y,s,n) G(TextOutA,P(d),x,y,P(s),n)
#define GetCharacterPlacementW(d,s,n,w,g,f) G(GetCharacterPlacementW,P(d),P(s),n,w,P(g),f)
#define GetGlyphOutlineW(d,i,f,m,n,b,t) G(GetGlyphOutlineW,P(d),i,f,P(m),n,P(b),P(t))
#define GetFontLanguageInfo(d) G(GetFontLanguageInfo,P(d))
#define TranslateCharsetInfo(s,p,f) G(TranslateCharsetInfo,P(s),P(p),f)
#define GetOutlineTextMetricsA(d,n,p) G(GetOutlineTextMetricsA,P(d),n,P(p))
#define SaveDC(d) G(SaveDC,P(d))
#define RestoreDC(d,i) G(RestoreDC,P(d),i)
#define SetViewportOrgEx(d,x,y,p) G(SetViewportOrgEx,P(d),x,y,P(p))
#define OffsetViewportOrgEx(d,x,y,p) G(OffsetViewportOrgEx,P(d),x,y,P(p))
#define SetWindowExtEx(d,x,y,p) G(SetWindowExtEx,P(d),x,y,P(p))
#define ScaleViewportExtEx(d,x,u,y,v,p) G(ScaleViewportExtEx,P(d),x,u,y,v,P(p))
#define GetClipBox(d,r) G(GetClipBox,P(d),P(r))
#define PtVisible(d,x,y) G(PtVisible,P(d),x,y)
#define RectVisible(d,r) G(RectVisible,P(d),P(r))
#define DeleteDC(d) G(DeleteDC,P(d))
int main(void)
{
    HDC screen=(HDC)0x4100;
#else
void start(void)
{
    HDC screen=GetDC(NULL);
#endif
    char narrowText[6];
    WCHAR wideText[8];
    narrowText[5]='!';
    HMODULE self=GetModuleHandleW(NULL);
    if (LoadStringA(self,37,narrowText,5)!=4 || narrowText[3]!='d' ||
        narrowText[4] || narrowText[5]!='!' || LoadStringW(self,39,wideText,8)!=5 ||
        wideText[4]!='r' || wideText[5] || LoadStringA(self,40,narrowText,5)) ExitProcess(33);
    const WCHAR *direct=NULL;
    if (LoadStringW(self,37,(WCHAR *)&direct,0)!=11 || !direct || direct[10]!='t') ExitProcess(33);
    HDC dc=CreateCompatibleDC(screen);
    HBITMAP other=CreateCompatibleBitmap(screen,6,4);
    if (!screen || !dc || !other) ExitProcess(1);
    HBITMAP icon=LoadBitmapA(self,MAKEINTRESOURCEA(101));
    HGDIOBJ previous=SelectObject(dc,icon);
    if (!icon || !previous || GetPixel(dc,0,0)!=RGB(255,0,0) ||
        GetPixel(dc,1,0)!=0 || GetPixel(dc,1,1)!=RGB(255,0,0) ||
        SelectObject(dc,previous)!=icon || !DeleteObject(icon)) ExitProcess(34);
    static BYTE pattern[4]={0x80,0,0x40,0};
    HBITMAP mono=CreateBitmap(2,2,1,1,pattern);
    BITMAP details;
    if (!mono || GetObjectA(mono,sizeof details,&details)!=sizeof details ||
        details.bmWidthBytes!=2 || details.bmBitsPixel!=1 ||
        SelectObject(dc,mono)!=previous || GetPixel(dc,0,0)!=0xffffff ||
        GetPixel(dc,0,1)!=0 || SelectObject(dc,previous)!=mono || !DeleteObject(mono)) ExitProcess(35);
    static LOGFONTA spec;
    spec.lfHeight=-24;
    spec.lfWeight=FW_BOLD;
    HFONT font=CreateFontIndirectA(&spec);
    HGDIOBJ saved=SelectObject(dc,font);
    static struct { TEXTMETRICW tm; DWORD guard; } metrics;
    metrics.guard=0x1234abcd;
    SIZE narrow,wide;
    if (!font || !saved || GetCurrentObject(dc,OBJ_FONT)!=font ||
        !GetTextMetricsW(dc,&metrics.tm) || metrics.guard!=0x1234abcd ||
        metrics.tm.tmHeight!=metrics.tm.tmAscent+metrics.tm.tmDescent) ExitProcess(17);
    if (!GetTextExtentPoint32A(dc,"Menu",4,&narrow) ||
        !GetTextExtentPoint32W(dc,L"Menu",4,&wide) || narrow.cx<=0 ||
        narrow.cx!=wide.cx || wide.cy!=metrics.tm.tmHeight) ExitProcess(18);
    static union { OUTLINETEXTMETRICA otm; BYTE bytes[1024]; } outline;
    CHARSETINFO charset;
    UINT need=GetOutlineTextMetricsA(dc,0,NULL);
    if (need<sizeof outline.otm || need>=sizeof outline.bytes) ExitProcess(27);
    outline.bytes[need]=77;
    if (GetOutlineTextMetricsA(dc,need,&outline.otm)!=need || outline.bytes[need]!=77 ||
        outline.otm.otmTextMetrics.tmHeight!=wide.cy || !outline.otm.otmEMSquare ||
        (UINT_PTR)outline.otm.otmpFamilyName<sizeof outline.otm ||
        (UINT_PTR)outline.otm.otmpFamilyName>=need) ExitProcess(28);
    if (!TranslateCharsetInfo((DWORD *)1252,&charset,TCI_SRCCODEPAGE) ||
        charset.ciCharset!=ANSI_CHARSET || GetFontLanguageInfo(dc)==GDI_ERROR) ExitProcess(29);
    static GCP_RESULTSW place;
    WCHAR ids[5]={0};
    int advances[4];
    place.lStructSize=sizeof place;
    place.nGlyphs=4;
    place.lpGlyphs=ids;
    place.lpDx=advances;
    if (!GetCharacterPlacementW(dc,L"Menu",4,0,&place,0) || place.nGlyphs!=4 ||
        !ids[0] || ids[4] || advances[0]<=0) ExitProcess(23);
    static MAT2 identity;
    identity.eM11.value=identity.eM22.value=1;
    GLYPHMETRICS gm;
    static BYTE mask[8192];
    DWORD format=GGO_GLYPH_INDEX|GGO_GRAY8_BITMAP;
    DWORD amount=GetGlyphOutlineW(dc,ids[0],format,&gm,0,NULL,&identity);
    if (!amount || amount>=sizeof mask || amount!=((gm.gmBlackBoxX+3)&~3u)*gm.gmBlackBoxY)
        ExitProcess(24);
    mask[amount]=91;
    if (GetGlyphOutlineW(dc,ids[0],format,&gm,amount,mask,&identity)!=amount ||
        mask[amount]!=91) ExitProcess(25);
    unsigned peak=0;
    for (DWORD i=0;i<amount;i++) if (mask[i]>peak) peak=mask[i];
    if (!peak || peak>64) ExitProcess(26);
    HBITMAP canvas=CreateCompatibleBitmap(screen,160,64);
    HGDIOBJ prev=SelectObject(dc,canvas);
    RECT area={0,0,0,0},box={0,0,96,40};
    if (!canvas || !prev || DrawTextA(dc,"Menu",-1,&area,DT_SINGLELINE|DT_CALCRECT)!=wide.cy ||
        area.right!=wide.cx || area.bottom!=wide.cy) ExitProcess(20);
    SetBkColor(dc,RGB(0,0,0));
    SetTextColor(dc,RGB(255,0,0));
    SetBkMode(dc,TRANSPARENT);
    if (SetPixel(dc,96,4,RGB(0,255,0))!=RGB(0,255,0) ||
        !ExtTextOutW(dc,0,0,ETO_OPAQUE|ETO_CLIPPED,&box,L"Menu",4,NULL) ||
        GetPixel(dc,96,4)!=RGB(0,255,0) || GetPixel(dc,95,39)!=0) ExitProcess(21);
    unsigned ink=0;
    for (int y=0;y<40 && !ink;y++) for (int x=0;x<96;x++) {
        COLORREF c=GetPixel(dc,x,y);
        if (GetRValue(c)>128 && GetGValue(c)<64) { ink=1; break; }
    }
    if (!ink || !TextOutA(dc,-4,32,"Text",4) ||
        SelectObject(dc,prev)!=canvas || !DeleteObject(canvas)) ExitProcess(22);
    if (SelectObject(dc,saved)!=font || !DeleteObject(font)) ExitProcess(19);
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
    static struct { DIBSECTION section; DWORD guard; } obj;
    obj.guard=0xfeed1234;
    if (GetCurrentObject(dc,OBJ_BITMAP)!=dib ||
        GetObjectA(dib,0,NULL)!=sizeof(BITMAP) ||
        GetObjectW(dib,sizeof(DIBSECTION),&obj.section)!=sizeof(DIBSECTION) ||
        obj.section.dsBm.bmBits!=out.bits || obj.section.dsBm.bmWidthBytes!=12 ||
        obj.section.dsBmih.biWidth!=3 || obj.section.dsBmih.biHeight!=2 ||
        obj.section.dsBmih.biBitCount!=24 || obj.guard!=0xfeed1234) ExitProcess(14);
    if (GetObjectA(other,sizeof(BITMAP),&obj.section)!=sizeof(BITMAP) ||
        obj.section.dsBm.bmBits || obj.section.dsBm.bmWidth!=6 ||
        obj.section.dsBmih.biWidth!=3) ExitProcess(15);
#ifdef HOST_GDI
    assert(guest32_gdi_memory_dc(P(dc)) && !guest32_gdi_memory_dc(P(screen)));
#else
    if (!GetDeviceCaps(dc,HORZRES) || GetDeviceCaps(dc,HORZRES)!=GetDeviceCaps(screen,HORZRES))
        ExitProcess(16);
#endif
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
#ifdef HOST_GDI
    guest32_gdi_context(P(screen),12,8,0);
    assert(StretchBlt(screen,0,0,12,8,dc,0,0,3,2,SRCCOPY));
    assert(GetPixel(screen,5,5)==RGB(10,20,30));
    assert(SetPixel(screen,0,0,RGB(42,90,47))==RGB(42,90,47));
    guest32_gdi_context(P(screen),0,0,1);
    assert(guest32_gdi_visible());
    guest32_gdi_after_present();
    assert(!guest32_gdi_visible());
    guest32_gdi_after_present();
    guest32_gdi_context(P(screen),12,8,0);
    assert(StretchBlt(screen,0,0,12,8,dc,0,0,3,2,SRCCOPY));
    assert(guest32_gdi_visible());
    guest32_gdi_after_present();
    assert(!guest32_gdi_visible());
    guest32_gdi_context(P(screen),0,0,1);
#endif
    POINT origin;
    SIZE extent;
    RECT clip,partial={-4,-3,0,0};
    int level=SaveDC(dest);
    if (!level || !SetViewportOrgEx(dest,1,1,&origin) || origin.x || origin.y ||
        !OffsetViewportOrgEx(dest,1,0,&origin) || origin.x!=1 || origin.y!=1 ||
        !SetWindowExtEx(dest,2,3,&extent) || extent.cx!=1 || extent.cy!=1 ||
        !ScaleViewportExtEx(dest,2,1,2,1,&extent)) ExitProcess(30);
    if (GetClipBox(dest,&clip)!=SIMPLEREGION || clip.left!=-2 || clip.bottom!=3 ||
        !PtVisible(dest,-2,-1) || PtVisible(dest,4,0) || !RectVisible(dest,&partial) ||
        SetPixel(dest,-2,-1,RGB(5,7,9))!=RGB(5,7,9)) ExitProcess(31);
    if (!SaveDC(dest) || SelectObject(dest,old)!=other || !RestoreDC(dest,-1) ||
        GetCurrentObject(dest,OBJ_BITMAP)!=other || !RestoreDC(dest,level) ||
        GetPixel(dest,0,0)!=RGB(5,7,9)) ExitProcess(32);
    RECT fill={1,1,3,3};
    HBRUSH brush=GetSysColorBrush(COLOR_HIGHLIGHT);
    if (!brush || !FillRect(dest,&fill,brush) || GetPixel(dest,2,2)!=GetSysColor(COLOR_HIGHLIGHT) ||
        GetPixel(dest,0,0)!=RGB(5,7,9)) ExitProcess(36);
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
    assert(!guest32_gdi_memory_dc(P(dc)) && !mappings && !DeleteDC(dc) && !DeleteObject(dib));
#else
    ReleaseDC(NULL,screen);
#endif
    ExitProcess(0);
}
