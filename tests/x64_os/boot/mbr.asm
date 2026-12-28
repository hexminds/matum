; boot/mbr.asm — 16-bit MBR bootloader (LBA 0, loaded at 0x7C00)
; Loads Stage 2 (loader.bin, LBA 1..4 -> 0x7E00) and Kernel PE64 (LBA 5..68 -> 0x10000)

bits 16
org 0x7C00

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov [boot_drive], dl

    ; Print 'M' to Bochs 0xE9 debug port
    mov al, 'M'
    out 0xE9, al

    ; Load Stage 2 loader (4 sectors = 2KB from LBA 1 to 0x0000:0x7E00)
    mov word [dap_count], 4
    mov word [dap_offset], 0x7E00
    mov word [dap_segment], 0x0000
    mov dword [dap_lba_lo], 1
    mov dword [dap_lba_hi], 0
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc disk_err

    ; Load Kernel PE64 (64 sectors = 32KB from LBA 5 to 0x1000:0x0000 = phys 0x10000)
    mov word [dap_count], 64
    mov word [dap_offset], 0x0000
    mov word [dap_segment], 0x1000
    mov dword [dap_lba_lo], 5
    mov dword [dap_lba_hi], 0
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc disk_err

    mov al, 'B'
    out 0xE9, al

    mov dl, [boot_drive]
    jmp 0x0000:0x7E00

disk_err:
    mov al, '!'
    out 0xE9, al
.halt:
    cli
    ; nop 占掉原 hlt 的 1 字节：Bochs 对「IF=0 时执行 HLT」会弹 WARNING 框（BUG-018）
    nop
    jmp .halt

boot_drive: db 0

align 4
dap:
    db 0x10         ; size of DAP (16 bytes)
    db 0x00         ; reserved
dap_count:
    dw 0            ; sectors to read
dap_offset:
    dw 0            ; destination offset
dap_segment:
    dw 0            ; destination segment
dap_lba_lo:
    dd 0            ; LBA low 32 bits
dap_lba_hi:
    dd 0            ; LBA high 32 bits

times 510 - ($ - $$) db 0
dw 0xAA55
