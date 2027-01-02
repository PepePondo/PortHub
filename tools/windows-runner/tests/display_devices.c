#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "../src/display_devices.inc"

int main(void)
{
    _Static_assert(sizeof(display_a)==sizeof(DISPLAY_DEVICEA),"display size");
    struct { display_a d; uint32_t guard; } result={.guard=0x12345678};
    DISPLAY_DEVICEA sdk;
    result.d.size=sizeof sdk-1;
    assert(!enum_devices_a(NULL,0,&result.d,0));
    assert(result.d.size==sizeof sdk-1);
    result.d.size=sizeof sdk;
    assert(!enum_devices_a(NULL,1,&result.d,0));
    assert(!enum_devices_a(NULL,0,NULL,0));
    assert(enum_devices_a(NULL,0,&result.d,0));
    memcpy(&sdk,&result.d,sizeof sdk);
    assert(!strcmp(sdk.DeviceName,"\\\\.\\DISPLAY1"));
    assert(!strcmp(sdk.DeviceString,"Android Vulkan"));
    assert(sdk.StateFlags==(DISPLAY_DEVICE_ATTACHED_TO_DESKTOP|DISPLAY_DEVICE_PRIMARY_DEVICE));
    assert(enum_devices_a(sdk.DeviceName,0,&result.d,0));
    assert(!enum_devices_a(sdk.DeviceName,1,&result.d,0));
    memcpy(&sdk,&result.d,sizeof sdk);
    assert(!strcmp(sdk.DeviceName,"\\\\.\\DISPLAY1\\Monitor0"));
    assert(!strcmp(sdk.DeviceString,"Android Display"));
    assert(sdk.StateFlags==(DISPLAY_DEVICE_ACTIVE|DISPLAY_DEVICE_ATTACHED));
    assert(!sdk.DeviceID[0] && !sdk.DeviceKey[0] && result.guard==0x12345678);
    return 0;
}
