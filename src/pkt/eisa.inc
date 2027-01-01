; eisa.inc - EISA card detection. Identifier of slot n: 4 bytes at nC80h.
; CF=0 when the board has an EISA bus: BIOS signature and motherboard identifier at 0C80h
eisa_check:
        push es
        mov  ax,0F000h
        mov  es,ax
        cmp  dword [es:0FFD9h],'EISA'
        pop  es
        jne  .no
        mov  dx,0C80h
        in   al,dx
        cmp  al,0FFh
        je   .no
        test al,80h
        jnz  .no
        clc
        ret
.no:    stc
        ret
; BX = slot number -> AX = manufacturer, DX = product (bytes swapped as in the 3Com registers), CF=1: empty
eisa_id:mov  dx,bx
        shl  dx,12
        add  dx,0C80h
        in   ax,dx
        cmp  ax,-1
        je   .no
        push ax
        add  dx,2
        in   ax,dx
        mov  dx,ax
        pop  ax
        clc
        ret
.no:    stc
        ret
