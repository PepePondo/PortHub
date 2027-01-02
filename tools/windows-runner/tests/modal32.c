// Same initialization against Windows and the PE32 dialog dispatcher.
// The automated guest ends in WM_INITDIALOG. Build with VISIBLE_DIALOG
// for the separate selection fixture on Android.
#include <windows.h>
#include <stdint.h>
#ifdef HOST_MODAL
#include <assert.h>
#include <stdio.h>
#include <stdatomic.h>
#include "resource_host32.h"
typedef uint32_t u32;
typedef uint16_t u16;
static u32 guest32_window_call(u32,u32,u32,u32,u32,const u32 *);
static int read_key32(u16 *dst,unsigned cap,u32 address,int wide)
{
    if (wide) return !!lstrcpynW(dst,(void *)address,cap);
    return MultiByteToWideChar(CP_UTF8,0,(void *)address,-1,dst,cap)>0;
}
static char *w2u(const u16 *text,int n)
{
    char *p=malloc(1024);
    assert(p && WideCharToMultiByte(CP_UTF8,0,text,n,p,1024,NULL,NULL)>0);
    return p;
}
static void set_last_error(u32 value) { SetLastError(value); }
#include "../src/dialog32.inc"
static u32 invoke(const char *name,const u32 *args)
{
    u32 ret;
    assert(dialog_request32(name,args,&ret));
    return ret;
}
#define A(n,...) invoke(#n,(u32[]){__VA_ARGS__})
#define P(p) ((u32)(uintptr_t)(p))
#define ShowOwnedPopups(w,b) A(ShowOwnedPopups,P(w),b)
#define SendDlgItemMessageA(w,i,m,p,l) A(SendDlgItemMessageA,P(w),i,m,P(p),P(l))
#define GetDlgItem(w,i) ((HWND)A(GetDlgItem,P(w),i))
#define GetDlgCtrlID(w) A(GetDlgCtrlID,P(w))
#define GetNextDlgTabItem(w,h,b) ((HWND)A(GetNextDlgTabItem,P(w),P(h),b))
#define EnableWindow(w,b) A(EnableWindow,P(w),b)
#define SendMessageA(w,m,p,l) A(SendMessageA,P(w),m,P(p),P(l))
#define GetParent(w) ((HWND)A(GetParent,P(w)))
#define IsChild(w,c) A(IsChild,P(w),P(c))
#define EndDialog(w,v) A(EndDialog,P(w),v)
#define DialogBoxParamA(h,id,w,fn,l) A(DialogBoxParamA,P(h),P(id),P(w),P(fn),l)
static u32 guest32_window_call(u32 f,u32 h,u32 m,u32 w,u32 l,const u32 *unused)
{
    return ((DLGPROC)f)((HWND)h,m,w,l);
}
static int shows;
int guest32_modal(const dialog32 *d,int *selected)
{
    assert(d->rows==2 && d->selection==0 && d->strings[1][0]=='B');
    shows++;
    *selected=1;
    return IDOK;
}
#endif
static volatile int changed;
static INT_PTR CALLBACK receive(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    if (msg==WM_INITDIALOG) {
        HWND list=GetDlgItem(w,100),ok=GetDlgItem(w,IDOK),cancel=GetDlgItem(w,IDCANCEL);
        if (!list || !ok || !cancel || GetDlgItem(w,999) || GetDlgCtrlID(list)!=100 ||
            GetParent(list)!=w || !IsChild(w,list)) ExitProcess(1);
        if (GetNextDlgTabItem(w,list,FALSE)!=ok || GetNextDlgTabItem(w,ok,TRUE)!=list) ExitProcess(2);
        EnableWindow(ok,FALSE);
        if (GetNextDlgTabItem(w,list,FALSE)!=cancel) ExitProcess(3);
        EnableWindow(ok,TRUE);
        if (SendMessageA(list,LB_ADDSTRING,0,(LPARAM)"Red")!=0 ||
            SendMessageA(list,LB_ADDSTRING,0,(LPARAM)"Blue")!=1 ||
            SendMessageA(list,LB_GETCOUNT,0,0)!=2 || SendDlgItemMessageA(w,100,LB_GETCOUNT,0,0)!=2 ||
            SendMessageA(list,LB_SETCURSEL,0,0)!=0) ExitProcess(4);
#ifdef HOST_MODAL
        if (!ShowOwnedPopups(NULL,FALSE) || !current_dialog32->hidden ||
            !ShowOwnedPopups(NULL,TRUE) || current_dialog32->hidden) ExitProcess(8);
#endif
        if (lp==73 && !EndDialog(w,0x1234)) ExitProcess(5);
        return TRUE;
    }
    if (msg==WM_COMMAND) {
        if (LOWORD(wp)==100 && HIWORD(wp)==LBN_SELCHANGE) {
            changed=SendMessageA((HWND)lp,LB_GETCURSEL,0,0)==1;
            return TRUE;
        }
        if (LOWORD(wp)==IDOK || LOWORD(wp)==IDCANCEL) {
            EndDialog(w,LOWORD(wp)==IDOK && changed ? 0x1234 : 99);
            return TRUE;
        }
    }
    return FALSE;
}
#ifdef HOST_MODAL
int main(void)
#else
void start(void)
#endif
{
    HINSTANCE self=GetModuleHandleW(NULL);
    if (DialogBoxParamA(self,MAKEINTRESOURCEA(201),NULL,receive,73)!=0x1234) ExitProcess(6);
#if defined(HOST_MODAL) || defined(VISIBLE_DIALOG)
    if (DialogBoxParamA(self,MAKEINTRESOURCEA(201),NULL,receive,0)!=0x1234) ExitProcess(7);
#endif
#ifdef HOST_MODAL
    assert(shows==1 && !current_dialog32);
    SetLastError(0);
    assert(!A(WinHelpA,0,0,HELP_CONTEXT,1) && GetLastError()==ERROR_NOT_SUPPORTED);
#endif
    ExitProcess(0);
}
