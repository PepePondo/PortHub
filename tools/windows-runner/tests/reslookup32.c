#include <windows.h>
#include <stdint.h>
#ifdef HOST_TEST
#include <assert.h>
#include "resource_host32.h"
int main(void)
{
    const uint8_t *base=(void *)GetModuleHandleW(NULL);
    const IMAGE_NT_HEADERS32 *nt=(void *)(base+((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_RESOURCE];
    const uint16_t *names[]={NULL,L"example"};
    uint32_t len;
    const uint8_t *p=resource_named32(base,nt->OptionalHeader.SizeOfImage,dir.VirtualAddress,
        dir.Size,10,(uintptr_t)names[1],&len,names);
    assert(p && len==4 && p[0]==42);
    return 0;
}
#else
void start(void)
{
    HRSRC r=FindResourceA(NULL,"example",RT_RCDATA);
    if (!r || r!=FindResourceW(NULL,L"EXAMPLE",MAKEINTRESOURCEW(10)) ||
        SizeofResource(NULL,r)!=4) ExitProcess(1);
    HGLOBAL h=LoadResource(NULL,r);
    BYTE *p=LockResource(h);
    if (!p || *p!=42 || FreeResource(h)) ExitProcess(2);
    ExitProcess(0);
}
#endif
