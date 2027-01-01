; GFX mode - draws a pattern in a graphics mode and waits for a key (screenshot test). Argument: one letter
;  a = 13h, x = mode X 320x240, c = 12h, e = 0Dh, 4 = CGA 4, 6 = CGA 6, z = hang in a loop (interrupts on)
bits 16
cpu 386
org 100h
        mov  al,[82h]
        cmp  al,'z'
        je   $
        mov  si,tab
.f:     cmp  al,[si]
        je   .m
        add  si,2
        cmp  byte [si],0
        jne  .f
        ret
.m:     mov  bl,al
        movzx ax,byte [si+1]
        int  10h
        cmp  bl,'x'
        jne  .d
        mov  dx,3C4h                    ; mode X
        mov  ax,0604h
        out  dx,ax
        mov  ax,0100h
        out  dx,ax
        mov  dx,3C2h
        mov  al,0E3h
        out  dx,al
        mov  dx,3C4h
        mov  ax,0300h
        out  dx,ax
        mov  dx,3D4h
        mov  al,11h
        out  dx,al
        inc  dx
        in   al,dx
        and  al,7Fh
        out  dx,al
        dec  dx
        mov  si,crt
        mov  cx,10
.c:     lodsw
        out  dx,ax
        loop .c
        mov  ax,0A000h
        mov  es,ax
        mov  bp,4
        mov  ax,0102h
.p:     mov  dx,3C4h
        out  dx,ax
        push ax
        xor  di,di
        mov  cx,19200
.px:    mov  ax,di
        add  al,ah
        rol  al,1
        add  ax,bp
        stosb
        loop .px
        pop  ax
        shl  ah,1
        dec  bp
        jnz  .p
        jmp  .k
.d:     mov  cx,0                       ; pixels through the BIOS: the colour depends on X and Y
.y:     mov  dx,cx
        push cx
        mov  cx,0
.x:     mov  al,cl
        xor  al,dl
        add  al,ch
        and  al,0Fh
        cmp  bl,'a'
        jne  .n
        mov  al,cl
        add  al,dl
.n:     cmp  bl,'4'
        jne  .n4
        and  al,3
.n4:    cmp  bl,'6'
        jne  .n6
        and  al,1
.n6:    push bx
        xor  bh,bh
        mov  ah,0Ch
        int  10h
        pop  bx
        add  cx,3
        cmp  cx,320
        jb   .x
        pop  cx
        add  cx,1
        cmp  cx,200
        jb   .y
.k:     mov  ah,0
        int  16h
        mov  ax,3
        int  10h
        ret
tab     db 'a',13h,'x',13h,'c',12h,'e',0Dh,'4',4,'6',6,0
crt     dw 0D06h,3E07h,4109h,0EA10h,0AC11h,0DF12h,0014h,0E715h,0616h,0E317h
