; PNPOFF - disables ISA PnP cards and clears their I/O and IRQ, as on a board without a PnP BIOS (for tests only)
bits 16
org 100h
        mov  cx,4
.card:  push cx
        mov  ax,0202h
        call w
        mov  dx,279h
        xor  al,al
        out  dx,al
        out  dx,al
        mov  al,6Ah
        mov  cx,32
.k:     out  dx,al
        mov  ah,al
        shr  ah,1
        xor  al,ah
        and  al,1
        ror  al,1
        or   al,ah
        loop .k
        pop  cx
        mov  al,3
        mov  ah,cl
        call w
        mov  ax,0007h
        call w
        mov  ax,0030h
        call w
        mov  ax,0060h
        call w
        mov  ax,0061h
        call w
        mov  ax,0070h
        call w
        loop .card
        mov  ax,0202h
w:      mov  dx,279h
        out  dx,al
        mov  al,ah
        mov  dx,0A79h
        out  dx,al
        ret
