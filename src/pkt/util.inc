; util.inc - wypisywanie, liczby, opoznienia
hexnum: cmp  word [si],'0x'             ; AX = liczba szesnastkowa
        je   .p
        cmp  word [si],'0X'
        jne  .g
.p:     add  si,2
.g:     xor  dx,dx
        xor  cx,cx
.l:     mov  al,[si]
        sub  al,'0'
        jb   .e
        cmp  al,9
        jbe  .d
        mov  al,[si]
        or   al,20h
        sub  al,'a'-10
        cmp  al,10
        jb   .e
        cmp  al,15
        ja   .e
.d:     cbw
        shl  dx,4
        add  dx,ax
        inc  cx
        inc  si
        jmp  .l
.e:     mov  ax,dx
        cmp  cx,1
        ret

print:  push ax
        mov  ah,9
        int  21h
        pop  ax
        ret
putc:   push ax
        push dx
        mov  dl,al
        mov  ah,2
        int  21h
        pop  dx
        pop  ax
        ret
hex16:  xchg al,ah
        call hex8
        xchg al,ah
hex8:   push ax
        shr  al,4
        call hex4
        pop  ax
hex4:   push ax
        and  al,15
        cmp  al,10
        sbb  al,69h
        das
        call putc
        pop  ax
        ret
dec8:   aam
        push ax
        mov  al,ah
        or   al,al
        jz   .o
        add  al,'0'
        call putc
.o:     pop  ax
        add  al,'0'
        jmp  putc
; CX = milisekundy, zegar odswiezania pamieci (port 61h, bit 4, co 15 us)
delay_ms:
        push ax
        push bx
        push cx
        push dx
.ms:    mov  dx,66
        call .ticks
        loop .ms
        pop  dx
        pop  cx
        pop  bx
        pop  ax
        ret
.ticks: in   al,61h                     ; DX x 15 us; niszczy AX, BX, DX
        mov  ah,al
        xor  bx,bx
.w:     in   al,61h
        xor  al,ah
        test al,10h
        jnz  .g
        dec  bx                         ; awaryjnie, gdy bit nie zyje
        jnz  .w
.g:     dec  dx
        jnz  .ticks
        ret
