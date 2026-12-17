; kernel/isr.asm — 64-bit IDT loader, port I/O, and IRQ1 / spurious / exception ISR stubs
; Assembled with: tatum --syntax=nasm -f win64 -o isr.obj kernel/isr.asm

bits 64
default rel

section .text

global lidt_load
global outb
global inb
global cpu_sti
global cpu_cli
global cpu_hlt
global cpu_halt_loop
global isr_irq1_stub
global isr_spurious_stub
global isr_irq1_addr
global isr_spurious_addr
global isr_exc_stub_table_addr
global read_cr2
global trigger_ud
global invlpg_addr

extern kbd_irq_handler
extern isr_dispatch

; void lidt_load(void *idtr)  -- RCX = pointer to 10-byte IDTR
lidt_load:
    lidt [rcx]
    ret

; void outb(u16 port, u8 val) -- RCX = port, RDX = val
outb:
    mov al, dl
    mov dx, cx
    out dx, al
    ret

; u8 inb(u16 port) -- RCX = port, returns AL
inb:
    mov dx, cx
    xor eax, eax
    in al, dx
    ret

cpu_sti:
    sti
    ret

cpu_cli:
    cli
    ret

cpu_hlt:
    hlt
    ret

cpu_halt_loop:
    cli
.l:
    pause
    jmp .l

isr_irq1_stub:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call kbd_irq_handler
    mov rsp, rbp

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    iretq

isr_spurious_stub:
    iretq

isr_irq1_addr:
    lea rax, [rel isr_irq1_stub]
    ret

isr_spurious_addr:
    lea rax, [rel isr_spurious_stub]
    ret

; ---- 0..31 CPU exception stubs ----
; Error-code vectors (8/10/11/12/13/14/17/21/29/30): the CPU already pushed the
; error code, so the stub only pushes the vector number. Every other vector pushes
; a dummy error code (0) first, then the vector number. Both paths leave a uniform
; frame above the saved registers:
;   [rsp+0] vec, [rsp+8] err, [rsp+16] rip, [rsp+24] cs, [rsp+32] rflags

isr_exc0_stub:
    push 0
    push 0
    jmp isr_common_stub
isr_exc1_stub:
    push 0
    push 1
    jmp isr_common_stub
isr_exc2_stub:
    push 0
    push 2
    jmp isr_common_stub
isr_exc3_stub:
    push 0
    push 3
    jmp isr_common_stub
isr_exc4_stub:
    push 0
    push 4
    jmp isr_common_stub
isr_exc5_stub:
    push 0
    push 5
    jmp isr_common_stub
isr_exc6_stub:
    push 0
    push 6
    jmp isr_common_stub
isr_exc7_stub:
    push 0
    push 7
    jmp isr_common_stub
isr_exc8_stub:
    push 8
    jmp isr_common_stub
isr_exc9_stub:
    push 0
    push 9
    jmp isr_common_stub
isr_exc10_stub:
    push 10
    jmp isr_common_stub
isr_exc11_stub:
    push 11
    jmp isr_common_stub
isr_exc12_stub:
    push 12
    jmp isr_common_stub
isr_exc13_stub:
    push 13
    jmp isr_common_stub
isr_exc14_stub:
    push 14
    jmp isr_common_stub
isr_exc15_stub:
    push 0
    push 15
    jmp isr_common_stub
isr_exc16_stub:
    push 0
    push 16
    jmp isr_common_stub
isr_exc17_stub:
    push 17
    jmp isr_common_stub
isr_exc18_stub:
    push 0
    push 18
    jmp isr_common_stub
isr_exc19_stub:
    push 0
    push 19
    jmp isr_common_stub
isr_exc20_stub:
    push 0
    push 20
    jmp isr_common_stub
isr_exc21_stub:
    push 21
    jmp isr_common_stub
isr_exc22_stub:
    push 0
    push 22
    jmp isr_common_stub
isr_exc23_stub:
    push 0
    push 23
    jmp isr_common_stub
isr_exc24_stub:
    push 0
    push 24
    jmp isr_common_stub
isr_exc25_stub:
    push 0
    push 25
    jmp isr_common_stub
isr_exc26_stub:
    push 0
    push 26
    jmp isr_common_stub
isr_exc27_stub:
    push 0
    push 27
    jmp isr_common_stub
isr_exc28_stub:
    push 0
    push 28
    jmp isr_common_stub
isr_exc29_stub:
    push 29
    jmp isr_common_stub
isr_exc30_stub:
    push 30
    jmp isr_common_stub
isr_exc31_stub:
    push 0
    push 31
    jmp isr_common_stub

; Common exception entry: save 15 GPRs (rax first), build the InterruptFrame in
; place, call isr_dispatch(frame) with RCX = frame pointer, then restore and iretq.
; On return, `add rsp, 16` discards the pushed vec + err (iretq does not pop err).
isr_common_stub:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    mov rbp, rsp
    mov rcx, rbp
    and rsp, -16
    sub rsp, 32
    call isr_dispatch
    mov rsp, rbp

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16
    iretq

; u64 read_cr2(void) -- returns CR2 (faulting linear address) in RAX
read_cr2:
    mov rax, cr2
    ret

; void trigger_ud(void) -- executes ud2 to raise #UD (vec 6); never returns
trigger_ud:
    ud2
    ret

; void invlpg_addr(u64 addr) -- invalidate TLB entry for linear address in RCX
invlpg_addr:
    invlpg [rcx]
    ret

; Table of 32 exception stub addresses, indexed by vector number.
isr_exc_stub_table:
    dq isr_exc0_stub
    dq isr_exc1_stub
    dq isr_exc2_stub
    dq isr_exc3_stub
    dq isr_exc4_stub
    dq isr_exc5_stub
    dq isr_exc6_stub
    dq isr_exc7_stub
    dq isr_exc8_stub
    dq isr_exc9_stub
    dq isr_exc10_stub
    dq isr_exc11_stub
    dq isr_exc12_stub
    dq isr_exc13_stub
    dq isr_exc14_stub
    dq isr_exc15_stub
    dq isr_exc16_stub
    dq isr_exc17_stub
    dq isr_exc18_stub
    dq isr_exc19_stub
    dq isr_exc20_stub
    dq isr_exc21_stub
    dq isr_exc22_stub
    dq isr_exc23_stub
    dq isr_exc24_stub
    dq isr_exc25_stub
    dq isr_exc26_stub
    dq isr_exc27_stub
    dq isr_exc28_stub
    dq isr_exc29_stub
    dq isr_exc30_stub
    dq isr_exc31_stub

isr_exc_stub_table_addr:
    lea rax, [rel isr_exc_stub_table]
    ret
