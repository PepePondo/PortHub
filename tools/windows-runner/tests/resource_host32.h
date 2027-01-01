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
