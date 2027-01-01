; SCRDUMP - zapisuje ekran tekstowy do A:\SCR.TXT (tylko do testow)
bits 16
org 100h
        cld
        mov  ax,0B800h
        mov  ds,ax
        xor  si,si
        mov  di,buf
        mov  bx,25
.r:     mov  cx,80
.c:     lodsw
        stosb
        loop .c
        mov  ax,0A0Dh
        stosw
        dec  bx
        jnz  .r
        push cs
        pop  ds
        mov  ah,3Ch
        xor  cx,cx
        mov  dx,fn
        int  21h
        mov  bx,ax
        mov  ah,40h
        mov  cx,25*82
        mov  dx,buf
        int  21h
        mov  ah,3Eh
        int  21h
        ret
fn      db 'A:\SCR.TXT',0
buf     equ $
