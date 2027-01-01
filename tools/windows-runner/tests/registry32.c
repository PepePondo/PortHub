// Run the guest build only under PortHub. Never write host registry keys.
#include <windows.h>
#include <stdint.h>
#ifdef HOST_REGISTRY
extern uint32_t guest32_registry(const char *,const uint32_t *);
#define R(fn,...) guest32_registry(#fn,(uint32_t[]){__VA_ARGS__})
#define P(x) ((uintptr_t)(x))
int main(void)
#else
#define R(fn,...) fn(__VA_ARGS__)
#define P(x) (x)
void start(void)
#endif
{
    HKEY key;
    DWORD result=0,value=123,type=0,n=0,how;
    if (R(RegCreateKeyExA,P(HKEY_CURRENT_USER),P("Software\\PortHubTest"),0,0,0,
          KEY_ALL_ACCESS,0,P(&key),P(&how)) || how!=1) ExitProcess(1);
    if (R(RegSetValueExA,P(key),P("Test"),0,REG_DWORD,P((BYTE *)&value),4) ||
        R(RegCloseKey,P(key)) || R(RegCloseKey,P(key))!=6) ExitProcess(2);
    if (R(RegOpenKeyExA,P(HKEY_CURRENT_USER),P("software\\porthubtest"),0,KEY_READ,P(&key)) ||
        R(RegQueryValueExA,P(key),P("test"),0,P(&type),0,P(&n)) || n!=4 || type!=REG_DWORD) ExitProcess(3);
    n=1;
    if (R(RegQueryValueExA,P(key),P("test"),0,0,P((BYTE *)&result),P(&n))!=234 || n!=4 || result ||
        R(RegQueryValueExA,P(key),P("test"),0,0,P((BYTE *)&result),P(&n)) || result!=value) ExitProcess(4);
    if (R(RegSetValueExA,P(key),0,0,REG_DWORD,P((BYTE *)&value),4)!=5 ||
        R(RegQueryValueExA,P(key),P("missing"),0,0,0,P(&n))!=2 ||
        R(RegCloseKey,P(key))) ExitProcess(5);
    ExitProcess(0);
}
