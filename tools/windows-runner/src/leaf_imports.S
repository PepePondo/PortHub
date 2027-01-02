// Windows x64 leaf functions translated by Box64. No stack frame, external
// symbols or relocations. Only the volatile Win64 registers may be changed.
.text
.intel_syntax noprefix
.Lbase:
#define LEAF(table, name) .quad .L##name - .Lbase ; .Lslow_##name: .quad 0
#include "leaf_imports.inc"
#undef LEAF

// GS points to the calling thread's teb_t. A DWORD index can have arbitrary
// high bits. Keep the same last-error and out-of-range behavior as shim_core.
.LTlsGetValue:
    mov DWORD PTR gs:[0x68], 0
    xor eax, eax
    mov ecx, ecx
    cmp ecx, 64
    jae .Lreturn
    mov rax, QWORD PTR gs:[rcx*8 + 0x1480]
.Lreturn:
    ret

.LTlsSetValue:
    xor eax, eax
    mov ecx, ecx
    cmp ecx, 64
    jae .Lreturn
    mov QWORD PTR gs:[rcx*8 + 0x1480], rdx
    mov eax, 1
    ret

.LGetCurrentThreadId:
    mov eax, DWORD PTR gs:[0x48]
    ret
.LGetLastError:
    mov eax, DWORD PTR gs:[0x68]
    ret
.LSetLastError:
    mov DWORD PTR gs:[0x68], ecx
    ret

// Load both ends before either store, including for overlapping memmove.
// Never read past the requested range. Keep the native diagnostic for bad
// memmove pointers and the existing libc implementation for larger copies.
.Lmemmove:
    test rcx, rcx
    jz .Lmove_native
    test rdx, rdx
    jz .Lmove_native
    cmp r8, 32
    jbe .Lcopy
.Lmove_native:
    jmp QWORD PTR [rip + .Lslow_memmove]
.Lmemcpy:
    cmp r8, 32
    jbe .Lcopy
    jmp QWORD PTR [rip + .Lslow_memcpy]
.Lcopy:
    mov rax, rcx
    cmp r8, 16
    jb .Lsmall
    movdqu xmm0, [rdx]
    movdqu xmm1, [rdx + r8 - 16]
    movdqu [rcx], xmm0
    movdqu [rcx + r8 - 16], xmm1
    ret
.Lsmall:
    cmp r8, 8
    jb .Lunder8
    movq xmm0, [rdx]
    movq xmm1, [rdx + r8 - 8]
    movq [rcx], xmm0
    movq [rcx + r8 - 8], xmm1
    ret
.Lunder8:
    cmp r8, 4
    jb .Lunder4
    movd xmm0, [rdx]
    movd xmm1, [rdx + r8 - 4]
    movd [rcx], xmm0
    movd [rcx + r8 - 4], xmm1
    ret
.Lunder4:
    cmp r8, 2
    jb .Llast
    movzx r9d, WORD PTR [rdx]
    movzx r10d, WORD PTR [rdx + r8 - 2]
    mov [rcx], r9w
    mov [rcx + r8 - 2], r10w
    ret
.Llast:
    test r8, r8
    jz .Lreturn
    mov r9b, [rdx]
    mov [rcx], r9b
    ret

// Keep the uncontended case in the translated caller. On failure the
// native path still handles recursion, futex registration and retries.
.LAcquireSRWLockExclusive:
    xor eax, eax
    mov edx, -1
    lock cmpxchg DWORD PTR [rcx], edx
    je .Lacquired
    jmp QWORD PTR [rip + .Lslow_AcquireSRWLockExclusive]
.LAcquireSRWLockShared:
    mov eax, DWORD PTR [rcx]
    test eax, eax
    js .LsharedSlow
    lea edx, [rax + 1]
    lock cmpxchg DWORD PTR [rcx], edx
    je .Lacquired
.LsharedSlow:
    jmp QWORD PTR [rip + .Lslow_AcquireSRWLockShared]
.LEnterCriticalSection:
    xor eax, eax
    mov edx, 1
    lock cmpxchg DWORD PTR [rcx + 8], edx
    jne .LenterSlow
    mov eax, DWORD PTR gs:[0x48]
    mov QWORD PTR [rcx + 16], rax
    mov DWORD PTR [rcx + 12], edx
.Lacquired:
    xor eax, eax
    ret
.LenterSlow:
    jmp QWORD PTR [rip + .Lslow_EnterCriticalSection]
