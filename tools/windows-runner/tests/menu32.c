#include <windows.h>
#include <stdint.h>
#ifdef HOST_MENU
typedef uint32_t u32;
#include "../src/menu32.inc"
#define M(fn,...) menu_request32(#fn,(const u32[]){__VA_ARGS__})
#define P(x) ((u32)(uintptr_t)(x))
#define CreateMenu() ((HMENU)M(CreateMenu,0))
#define CreatePopupMenu() ((HMENU)M(CreatePopupMenu,0))
#define AppendMenuA(h,f,i,t) M(AppendMenuA,P(h),f,P(i),P(t))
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
    HMENU root=CreateMenu(),sub=CreatePopupMenu();
    if (!root || !sub || !AppendMenuA(root,MF_POPUP,(UINT_PTR)sub,"File") ||
        !AppendMenuA(sub,MF_STRING,12,"Open")) ExitProcess(1);
    if (GetMenuItemCount(root)!=1 || GetSubMenu(root,0)!=sub ||
        GetMenuItemID(root,0)!=UINT_MAX || GetMenuItemID(sub,0)!=12) ExitProcess(2);
    if (CheckMenuItem(root,12,MF_CHECKED) || EnableMenuItem(sub,0,MF_BYPOSITION|MF_GRAYED) ||
        (GetMenuState(sub,12,0)&9)!=9) ExitProcess(3);
    WCHAR label[8];
    if (!ModifyMenuA(sub,0,MF_BYPOSITION,23,"Exit") ||
        GetMenuStringW(sub,23,label,8,0)!=4 || label[3]!='t' || label[4]) ExitProcess(4);
#ifdef HOST_MENU
    if (AppendMenuA(sub,MF_POPUP,root,"cycle")) ExitProcess(6);
#endif
    if (!DestroyMenu(root) || IsMenu(sub)) ExitProcess(5);
    ExitProcess(0);
}
