#include <windows.h>
#include <assert.h>
#define SEH32_HOST
#include "../src/exception32.inc"
_Static_assert(sizeof(EXCEPTION_RECORD)==80,"i386 exception record");
_Static_assert(sizeof(CONTEXT)==716 && offsetof(CONTEXT,Eip)==46*4 && offsetof(CONTEXT,Esp)==49*4,"i386 context");
static unsigned calls;
word guest32_handler(word fn,const word *args,unsigned count)
{
    calls=10*calls+fn;
    if (count==1) {
        EXCEPTION_POINTERS *p=(void *)args[0];
        assert(p->ExceptionRecord->ExceptionCode==0xe0421001 && p->ContextRecord->Eip==0x401234);
        return fn==2 ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
    }
    assert(count==4 && *(word *)args[0]==0xe0421001);
    return fn==4 ? 0 : 1;
}
int main(void)
{
    exception32 e={0};
    e.record[0]=0xe0421001;
    e.context[46]=0x401234;
    word frames[4]={0,3,UINT32_MAX,4};
    frames[0]=LOW(frames+2);
    word head=LOW(frames),low=head,high=head+sizeof frames;
    word second=registration("AddVectoredExceptionHandler",(word[]){0,2});
    word first=registration("AddVectoredExceptionHandler",(word[]){1,1});
    assert(dispatch_exception(&e,&head,low,high) && calls==12);
    assert(registration("RemoveVectoredExceptionHandler",&first));
    assert(!registration("RemoveVectoredExceptionHandler",&first));
    assert(registration("RemoveVectoredExceptionHandler",&second));
    calls=0;
    assert(dispatch_exception(&e,&head,low,high) && calls==34);
    assert(!walk_frames(&e,&head,low,high,1,frames[0]) && head==frames[0]);
    assert(walk_frames(&e,&head,low,high,1,0)<0);
    head=UINT32_MAX;
    assert(!registration("SetUnhandledExceptionFilter",(word[]){2}));
    assert(dispatch_exception(&e,&head,low,high));
    e.record[1]=EXCEPTION_NONCONTINUABLE;
    assert(!dispatch_exception(&e,&head,low,high));
    return 0;
}
