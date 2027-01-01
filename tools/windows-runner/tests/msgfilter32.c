// Simulate only the guest queue callback ABI. No desktop registration.
#include <stdint.h>
#include <stdatomic.h>
#include <assert.h>
#include <string.h>
typedef uint32_t u32;
static u32 guest32_notify(u32,u32,u32,u32);
#include "../src/msgfilter32.inc"
static u32 trace,newer;
static u32 guest32_notify(u32 fn,u32 code,u32 remove,u32 msg)
{
    assert(!code && remove==1 && msg==123);
    trace=trace*10+(fn&15);
    if ((fn&15)==2)
        assert(filter_request32("UnhookWindowsHookEx",(u32[]){newer},77));
    return filter_request32("CallNextHookEx",(u32[]){0,code,remove,msg},77);
}
int main(void)
{
    u32 args[]={3,0x10001,0,77};
    assert(!filter_request32("SetWindowsHookExA",args,78));
    u32 first=filter_request32("SetWindowsHookExA",args,77);
    args[1]++;
    newer=filter_request32("SetWindowsHookExA",args,77);
    assert(first && newer && newer!=first);
    filter_message32(1,123);
    assert(trace==21);
    filter_message32(1,123);
    assert(trace==211);
    assert(filter_request32("UnhookWindowsHookEx",(u32[]){first},77));
    assert(!filter_request32("UnhookWindowsHookEx",(u32[]){first},77));
    filter_message32(1,123);
    assert(trace==211);
    return 0;
}
