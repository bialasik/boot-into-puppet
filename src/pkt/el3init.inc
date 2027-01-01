; el3init.inc - shared loading part for 3Com cards (3C59x, 3C90x)
; AL = window
win:    mov  ah,C_WIN>>8
        jmp  cmd

; MAC from EEPROM -> [mac]; on error CF=1, DX=message
getmac:
        xor  al,al
        call win
        mov  bx,[macword]
        mov  di,mac
.r:     call eeprom
        jc   .bad
        xchg al,ah
        stosw
        inc  bx
        cmp  di,mac+6
        jb   .r
        mov  ax,[mac]
        and  ax,[mac+2]
        inc  ax
        jz   .bad
        mov  ax,[mac]
        or   ax,[mac+2]
        or   ax,[mac+4]
        jz   .bad
        clc
        ret
.bad:   mov  dx,m_eeprom
        stc
        ret
eeprom: call .wait              ; BX = address -> AX
        jc   .r
        mov  al,bl
        or   al,80h
        xor  ah,ah
        out  dx,ax
        call .wait
        jc   .r
        inc  dx                 ; the data is one word further
        inc  dx
        in   ax,dx
        clc
.r:     ret
.wait:  push cx
        xor  cx,cx
        mov  dx,[io]
        add  dx,[eecmd]
.w:     in   ax,dx
        test ah,[eebusy]
        jz   .k
        in   al,61h
        loop .w
        pop  cx
        stc
        ret
.k:     pop  cx
        clc
        ret

setmac:
        mov  al,2               ; station address
        call win
        mov  dx,[io]
        mov  si,mac
        mov  cx,3
.a:     lodsw
        out  dx,ax
        add  dx,2
        loop .a
        xor  ax,ax
        mov  cx,3
.k:     out  dx,ax
        add  dx,2
        loop .k
        ret
; AL = connector: written to InternalConfig (from [icfg]) and MediaStatus
setxcvr:mov  [xcvr],al
        mov  al,3
        call win
        mov  al,[xcvr]
        movzx ebx,al
        shl  ebx,20
        mov  eax,[icfg]
        and  eax,0FE0FFFFFh     ; connector type and autoselect
        or   eax,ebx
        mov  dx,[io]
        out  dx,eax
        cmp  byte [xcvr],3      ; BNC: DC converter
        jne  .nc
        mov  ax,C_COAXON
        call cmdw
        mov  cx,2
        call delay_ms
.nc:    mov  al,4
        call win
        mov  dx,[io]
        add  dx,0Ah
        in   ax,dx
        and  ax,~00C8h
        cmp  byte [xcvr],0
        jne  .x1
        or   al,0C0h            ; 10BASE-T: link check and jabber
.x1:    cmp  byte [xcvr],1
        jne  .x2
        or   al,8               ; AUI: SQE
.x2:    cmp  byte [xcvr],4
        je   .lb
        cmp  byte [xcvr],5
        jne  .x3
.lb:    or   al,80h
.x3:    out  dx,ax
        ret
; print the connector name [xcvr]
prmedia:mov  dx,m_media
        call print
        mov  bx,mediatab
        mov  al,[xcvr]
.n:     cmp  [bx+2],al
        je   .f
        add  bx,4
        cmp  word [bx],0
        jne  .n
        ret
.f:     mov  si,[bx]
.p:     lodsb
        or   al,al
        jz   .r
        call putc
        jmp  .p
.r:     ret
hw_fulldup:                     ; MacControl: full duplex
        mov  al,3
        call win
        mov  dx,[io]
        add  dx,6
        in   ax,dx
        or   al,20h
        out  dx,ax
        ret
; AL = PHY register -> AX
miird:  push bx
        push cx
        movzx bx,al
        movzx ax,byte [phy]
        shl  ax,5
        or   bx,ax
        or   bx,5800h           ; 1 01 10 phy reg
        mov  al,4
        call win
        mov  dx,[io]
        add  dx,8
        mov  cx,32
.pre:   mov  al,6
        call .clk
        loop .pre
        mov  cx,15
        shl  bx,1
.out:   shl  bx,1
        mov  al,4
        jnc  .z
        mov  al,6
.z:     call .clk
        loop .out
        xor  ebx,ebx
        mov  cx,19
.in:    xor  ax,ax
        out  dx,ax
        call .dly
        in   ax,dx
        shr  al,2
        rcl  ebx,1
        mov  ax,1
        out  dx,ax
        call .dly
        loop .in
        xor  ax,ax
        out  dx,ax
        mov  eax,ebx
        shr  eax,1
        test ebx,20000h         ; no answer from the PHY
        jz   .k
        mov  ax,-1
.k:     pop  cx
        pop  bx
        ret
.clk:   xor  ah,ah
        out  dx,ax
        call .dly
        or   al,1
        out  dx,ax
.dly:   push ax
        in   al,61h
        in   al,61h
        pop  ax
        ret

m_eeprom db 13,10,'Error: cannot read the card EEPROM.',13,10,'$'
m_media db 13,10,'Connector $'
mediatab dw s_auto,0FFh, s_tp,0, s_aui,1, s_bnc,3, s_tx,4, s_fx,5, s_mii,6, s_nway,8, 0,0
s_auto  db 'auto',0
s_tp    db 'tp',0
s_aui   db 'aui',0
s_bnc   db 'bnc',0
s_tx    db 'tx',0
s_fx    db 'fx',0
s_mii   db 'mii',0
s_nway  db 'nway',0
icfg    dd 0
macword dw 0Ah                  ; MAC: EEPROM words 0Ah..0Ch
eecmd   dw 0Ah                  ; EEPROM command port and busy bit mask (high byte)
eebusy  db 80h
xcvr    db 0
