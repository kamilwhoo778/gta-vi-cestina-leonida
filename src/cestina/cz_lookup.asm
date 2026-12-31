; Čeština: the game's text lookup asks the Czech table first (cestina.h). The LEONIDA tab's names code (a line of
; g_names at 0xE818800) begins with a jmp here instead of its first instruction; on a miss this runs that
; instruction and goes back behind it, so Leonida's labels and then the game's own lookup follow as before.
; In: esi = label hash (joaat). Hit: rax = a text object {vtable, char *} of the Czech table, ret from the game's
; lookup. Only rax, r10, r11 and the flags change, as in the names code. The table is off while CZ_REGION is 0
; or CZ_ON is 0.
;   region: u32 N, u32 0, u64 objects, u32 hashes[N] sorted; objects[N] = {u64 vtable, u64 text}
; Assembled bytes: CZ_CODE_HEX in cestina.h (cestina/mk_cestina.py --asm checks them).
BITS 64
%define CZ_CODE    0xE826000
%define CZ_REGION  0xE826100        ; u64 the table, 0 = not there
%define CZ_ON      0xE826108        ; u32 1 = on
%define LABELS     0xE806400        ; what the names code's first instruction points r10 at
%define NAMES_BACK 0xE818807        ; the names code behind its first instruction
org CZ_CODE
%define RVA(x) ($$ + (x) - CZ_CODE)

        mov     r10, [rel RVA(CZ_REGION)]
        test    r10, r10
        jz      .leo
        cmp     dword [rel RVA(CZ_ON)], 0
        je      .leo
        push    rcx
        push    rdx
        xor     ecx, ecx                ; lo
        mov     edx, [r10]              ; hi
.loop:  cmp     ecx, edx
        jae     .miss
        lea     eax, [rcx+rdx]
        shr     eax, 1
        mov     r11d, [r10+16+rax*4]
        cmp     esi, r11d
        je      .hit
        jb      .low
        lea     ecx, [rax+1]
        jmp     .loop
.low:   mov     edx, eax
        jmp     .loop
.hit:   shl     rax, 4
        add     rax, [r10+8]
        pop     rdx
        pop     rcx
        ret
.miss:  pop     rdx
        pop     rcx
.leo:   lea     r10, [rel RVA(LABELS)]
        jmp     RVA(NAMES_BACK)
