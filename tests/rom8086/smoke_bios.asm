; tests/rom8086/smoke_bios.asm
;
; 环境用例：手写的 64KB 系统 BIOS 镜像，不经过 matum。
; 它存在的唯一目的，是证明"判定通道"（nasm -f bin -> Bochs -> 端口 0xE9）
; 本身可用。发射用例失败时，先用它区分"是 matum 的问题"还是"是环境的问题"。
;
; 布局（与 matum 后端产出的镜像同构）：
;   偏移 0x0000  入口代码（复位向量远跳到这里）
;   偏移 0xFFF0  复位向量：jmp 0F000h:start
; 复位后 CS = F000，故整片 ROM 就是 F000 段内的一段，ORG 0 表示段内偏移等于文件偏移。

bits 16
org 0

start:
    cli
    mov ax, cs
    mov ds, ax
    mov si, msg
next:
    lodsb
    test al, al
    jz done
    out 0xE9, al          ; Bochs 的 port_e9_hack：字符直接进标准输出
    jmp next
done:
    ; nop 占掉原 hlt 的 1 字节：Bochs 对「IF=0 时执行 HLT」会弹模态 WARNING 框
    ; （[CPU0] HLT instruction with IF=0!），须点确定才继续，宿主看起来卡死。
    ; 等长替换保持镜像布局不变；run_rom 见到证据串就 kill，不会长期空转。
    nop
    jmp done

msg: db 'MATUM-SMOKE', 10, 0

    times 0FFF0h - ($ - $$) db 0
    jmp 0F000h:start
    times 65536 - ($ - $$) db 0
