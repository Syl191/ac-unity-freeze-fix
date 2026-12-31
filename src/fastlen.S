/* Replacement for one call to strlen() made by the game (see freeze.c).
 *
 * The game does   do { ...; i++; } while(i <= strlen(s));   on a text of
 * several hundred kilobytes, so the whole text is measured again for every
 * character. This returns the same value, but measures the text again only
 * when it may have changed.
 *
 * In: rdi = s (also in rbx), r13 = i. Out: rax = strlen(s).
 * Only registers that any function may change are modified. The previous
 * answer is kept 2 KB below the stack pointer, so it is private to each
 * thread. It is checked before use, and ignored if anything overwrote it:
 *   +0 s   +8 i   +16 length   +24 checksum
 */
    .intel_syntax noprefix
    .text
    .globl fastlen, fastlen_end
fastlen:
    lea     rdx, [rsp - 0x800]
    cmp     [rdx], rdi
    jne     measure
    mov     rcx, [rdx + 8]
    mov     rax, [rdx + 16]
    mov     r8, rdi
    xor     r8, rcx
    xor     r8, rax
    not     r8
    cmp     r8, [rdx + 24]
    jne     measure
    cmp     rcx, rax            /* the previous i was inside the text */
    ja      measure
    lea     r9, [rcx + 1]
    cmp     r9, r13             /* and i has moved by exactly one */
    jne     measure
    cmp     byte ptr [rdi + rax], 0   /* the text still ends there */
    jne     measure
    mov     cl, [rdi + r13 - 1]
    test    cl, cl              /* the text has become shorter */
    je      measure
    cmp     cl, 'U'             /* a field marker may start here: the game  */
    je      measure             /* handles it, so do not assume anything    */
    cmp     byte ptr [rdi + r13], 'U'
    je      measure
    jmp     store

measure:                        /* plain strlen, 16 bytes at a time */
    pxor    xmm0, xmm0
    mov     rax, rdi
    and     rax, -16
    movdqa  xmm1, [rax]
    pcmpeqb xmm1, xmm0
    pmovmskb r8d, xmm1
    mov     ecx, edi
    and     ecx, 15
    shr     r8d, cl
    test    r8d, r8d
    jz      next
    bsf     eax, r8d
    jmp     store
    .balign 16
next:
    add     rax, 16
    movdqa  xmm1, [rax]
    pcmpeqb xmm1, xmm0
    pmovmskb r8d, xmm1
    test    r8d, r8d
    jz      next
    bsf     r8d, r8d
    add     rax, r8
    sub     rax, rdi

store:
    mov     [rdx], rdi
    mov     [rdx + 8], r13
    mov     [rdx + 16], rax
    mov     r8, rdi
    xor     r8, r13
    xor     r8, rax
    not     r8
    mov     [rdx + 24], r8
    ret
fastlen_end:
