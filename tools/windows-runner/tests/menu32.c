#include <windows.h>
#include <stdint.h>
#ifdef HOST_MENU
typedef uint32_t u32;
#include <assert.h>
#include "resource_host32.h"
#include "../src/menu32.inc"
#define LoadMenuA(h,id) ((HMENU)M(LoadMenuA,P(h),P(id)))
#define GetMenuCheckMarkDimensions() M(GetMenuCheckMarkDimensions,0)
#define M(fn,...) menu_request32(#fn,(const u32[]){__VA_ARGS__})
#define P(x) ((u32)(uintptr_t)(x))
#define CreateMenu() ((HMENU)M(CreateMenu,0))
#define CreatePopupMenu() ((HMENU)M(CreatePopupMenu,0))
#define AppendMenuA(h,f,i,t) M(AppendMenuA,P(h),f,P(i),P(t))
#define LoadIconA(h,i) ((HICON)M(LoadIconA,P(h),P(i)))
#define LoadCursorA(h,i) ((HCURSOR)M(LoadCursorA,P(h),P(i)))
#define GetMenuItemInfoA(h,i,f,o) M(GetMenuItemInfoA,P(h),i,f,P(o))
#define SetMenuItemBitmaps(h,i,f,u,c) M(SetMenuItemBitmaps,P(h),i,f,P(u),P(c))
#define GetMenuItemCount(h) M(GetMenuItemCount,P(h))
#define GetSubMenu(h,i) ((HMENU)M(GetSubMenu,P(h),i))
#define GetMenuItemID(h,i) M(GetMenuItemID,P(h),i)
#define CheckMenuItem(h,i,f) M(CheckMenuItem,P(h),i,f)
#define EnableMenuItem(h,i,f) M(EnableMenuItem,P(h),i,f)
#define GetMenuState(h,i,f) M(GetMenuState,P(h),i,f)
#define ModifyMenuA(h,i,f,j,t) M(ModifyMenuA,P(h),i,f,j,P(t))
#define GetMenuStringW(h,i,b,n,f) M(GetMenuStringW,P(h),i,P(b),n,f)
#define DestroyMenu(h) M(DestroyMenu,P(h))
#define IsMenu(h) M(IsMenu,P(h))
int main(void)
#else
void start(void)
#endif
{
    HICON icon=LoadIconA(NULL,MAKEINTRESOURCEA(32512));
    HCURSOR arrow=LoadCursorA(NULL,MAKEINTRESOURCEA(32512));
    if (!icon || !arrow || arrow!=LoadCursorA(NULL,MAKEINTRESOURCEA(32512))) ExitProcess(9);
    if (!LoadCursorA(GetModuleHandleW(NULL),MAKEINTRESOURCEA(105)) ||
        LoadCursorA(GetModuleHandleW(NULL),MAKEINTRESOURCEA(106))) ExitProcess(9);
    HMENU loaded=LoadMenuA(GetModuleHandleW(NULL),MAKEINTRESOURCEA(102));
    if (!loaded || GetMenuItemID(GetSubMenu(loaded,0),1)!=43 || !DestroyMenu(loaded) ||
        !LOWORD(GetMenuCheckMarkDimensions())) ExitProcess(7);
#ifdef HOST_MENU
    u32 table=load_accel32(0,103),msg[]={0,WM_KEYDOWN,VK_F1};
    if (!table || shortcut32(table,msg,0)!=0x1002a || shortcut32(table,msg,8)) ExitProcess(8);
    for (int i=0;i<40;i++) {
        u32 len;
        const uint8_t *p=guest32_resource(0,4,102,&len);
        assert(p && len>8);
        const uint8_t *start=p+4;
        assert(!parse_menu32(&start,p+len-2,0));
    }
#endif
    HMENU root=CreateMenu(),sub=CreatePopupMenu();
    if (!root || !sub || !AppendMenuA(root,MF_POPUP,(UINT_PTR)sub,"File") ||
        !AppendMenuA(sub,MF_STRING,12,"Open")) ExitProcess(1);
    if (GetMenuItemCount(root)!=1 || GetSubMenu(root,0)!=sub ||
        GetMenuItemID(root,0)!=UINT_MAX || GetMenuItemID(sub,0)!=12) ExitProcess(2);
    if (CheckMenuItem(root,12,MF_CHECKED) || EnableMenuItem(sub,0,MF_BYPOSITION|MF_GRAYED) ||
        (GetMenuState(sub,12,0)&9)!=9) ExitProcess(3);
    HBITMAP check=CreateBitmap(8,8,1,1,NULL);
    MENUITEMINFOA item={sizeof item,MIIM_CHECKMARKS|MIIM_ID};
    if (!check || !SetMenuItemBitmaps(sub,12,MF_BYCOMMAND,NULL,check) ||
        !GetMenuItemInfoA(sub,0,TRUE,&item) || item.hbmpChecked!=check ||
        item.hbmpUnchecked || item.wID!=12 ||
        !SetMenuItemBitmaps(sub,12,MF_BYCOMMAND,NULL,NULL) || !DeleteObject(check)) ExitProcess(10);
    WCHAR label[8];
    if (!ModifyMenuA(sub,0,MF_BYPOSITION,23,"Exit") ||
        GetMenuStringW(sub,23,label,8,0)!=4 || label[3]!='t' || label[4]) ExitProcess(4);
#ifdef HOST_MENU
    if (AppendMenuA(sub,MF_POPUP,root,"cycle")) ExitProcess(6);
#endif
    if (!DestroyMenu(root) || IsMenu(sub)) ExitProcess(5);
    ExitProcess(0);
}
