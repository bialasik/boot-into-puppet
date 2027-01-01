; el3.inc - shared resident part for 3Com cards with the command register at 0Eh (3C59x, 3C90x)
C_WIN     equ 0800h
C_COAXON  equ 1000h
C_RXOFF   equ 1800h
C_RXON    equ 2000h
C_RXRESET equ 2800h
C_TXON    equ 4800h
C_TXOFF   equ 5000h
C_TXRESET equ 5800h
C_ACK     equ 6800h
C_INTEN   equ 7000h
C_INDEN   equ 7800h
C_FILTER  equ 8000h
C_TXTHR   equ 9800h
C_STATOFF equ 0B000h

cmdw:   call cmd                ; command, waiting until it is done
        push cx
        xor  cx,cx
.w:     in   ax,dx
        test ah,10h
        jz   .k
        in   al,61h             ; ~1 us
        loop .w
.k:     pop  cx
        ret
cmd:    mov  dx,[io]
        add  dx,0Eh
        out  dx,ax
        ret

hw_irqcheck:
        mov  dx,[io]
        add  dx,0Eh
        in   ax,dx
        shr  al,1
        cmc                     ; CF=1 when the card does not signal an interrupt
        ret

txstatus:
        mov  cx,31
.l:     mov  dx,[io]
        add  dx,1Bh
        in   al,dx
        test al,80h
        jz   .end
        out  dx,al              ; pop the entry
        test al,3Ch
        jz   .n
        inc  dword [st_oute]
        test al,30h             ; underrun / jabber needs a transmitter reset
        jz   .on
        mov  ax,C_TXRESET
        call cmdw
        mov  ax,C_TXTHR+7FFh
        call cmd
.on:    mov  ax,C_TXON
        call cmd
.n:     loop .l
.end:   ret

hw_setmode:                     ; CX = mode 1..6
        mov  bx,cx
        mov  al,[bx+.tab-1]
        mov  ah,C_FILTER>>8
        jmp  cmd
.tab    db 0,1,5,7,7,0Fh

; command list ended by -1
hw_stop:mov  si,stopseq
.l:     lodsw
        cmp  ax,-1
        je   .e
        call cmdw
        jmp  .l
.e:     ret
