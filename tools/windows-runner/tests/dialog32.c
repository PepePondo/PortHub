#include <windows.h>
void start(void)
{
    int result=MessageBoxA(NULL,"Choose No to verify the return value.",
        "PortHub input test",MB_YESNOCANCEL|MB_DEFBUTTON2);
    ExitProcess(result==IDNO ? 0 : result ? 2 : 1);
}
