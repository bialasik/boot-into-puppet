; IRQ9.COM - redirects INT 71h -> INT 0Ah as AT BIOSes do (SeaBIOS does not); for tests only
bits 16
org 100h
        jmp  i
h:      push ax
        mov  al,20h
        out  0A0h,al
        pop  ax
        int  0Ah
        iret
i:      mov  dx,h
        mov  ax,2571h
        int  21h
        mov  dx,i
        int  27h
