; IRQ9.COM - przekierowanie INT 71h -> INT 0Ah jak w BIOS-ach AT (SeaBIOS go nie ma); tylko do testow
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
