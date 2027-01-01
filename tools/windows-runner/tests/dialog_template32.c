// Read a synthetic dialog from a real PE image, including every truncation.
#include <windows.h>
#include <stdint.h>
#include <assert.h>
#include "resource_host32.h"
#include "../src/dialog_template32.inc"

int main(void)
{
    uint32_t n;
    const uint8_t *p=guest32_resource(0,5,201,&n);
    assert(p);
    static dialog32 d;
    d.handle=0xe000;
    assert(parse_dialog32(&d,p,n));
    assert(d.count==5 && d.items[0].kind==130 && d.items[1].kind==131);
    assert(dialog_item32(&d,100)==0xe002 && dialog_item32(&d,1)==0xe003);
    assert(!dialog_item32(&d,99) && dialog_index32(&d,0xe006)==-1);
    assert(dialog_tab32(&d,0,0)==0xe002 && dialog_tab32(&d,0xe002,1)==0xe005);
    d.items[2].style|=WS_DISABLED;
    assert(dialog_tab32(&d,0xe002,0)==0xe004);
    for (uint32_t i=0;i<n;i++) assert(!parse_dialog32(&d,p,i));
    return 0;
}
