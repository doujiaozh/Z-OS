BITS 16

section .ap_trampoline
global ap_trampoline_start
global ap_trampoline_end

ap_trampoline_start:
    cli
    cld
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00

    mov eax, 0x00008080
    lgdt [eax]

    mov eax, 0x00008090
    mov edx, [eax]
    mov esp, edx

    mov eax, cr4
    or eax, 0x000000A0
    mov cr4, eax

    mov eax, 0x000080A0
    mov eax, [eax]
    mov cr3, eax

    mov ecx, 0xC0000080
    rdmsr
    or eax, 0x00000100
    wrmsr

    mov eax, cr0
    or eax, 0x80000001
    mov cr0, eax

    jmp dword 0x08:trampoline_long

BITS 64
trampoline_long:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov rax, 0x00008098
    mov rax, [rax]
    jmp rax

BITS 16
ap_trampoline_end:
