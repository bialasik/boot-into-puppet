; mii.inc - link state through the PHY. The card supplies: miird (AL=register -> AX), hw_fulldup, PHY0
miilink:call findphy
        jc   .down
        mov  word [tries],35            ; up to 3.5 s for autonegotiation
.w:     mov  al,1                       ; the link bit is latched: read it twice
        call miird
        mov  al,1
        call miird
        and  al,24h
        cmp  al,24h                     ; finished and the link is up
        je   .up
        push ax
        mov  cx,100
        call delay_ms
        pop  ax
        dec  word [tries]
        jnz  .w
        test al,4
        jnz  .half                      ; link without autonegotiation: half duplex
.down:  mov  dx,m_down
        jmp  print
.up:    mov  al,5
        call miird
        mov  bx,ax
        mov  al,4
        call miird
        and  ax,bx
        mov  dx,m_100f
        test ah,1
        jnz  .full
        mov  dx,m_100h
        test al,80h
        jnz  .pr
        mov  dx,m_10f
        test al,40h
        jnz  .full
.half:  mov  dx,m_half
        jmp  .pr
.full:  push dx
        call hw_fulldup
        pop  dx
.pr:    jmp  print
findphy:mov  byte [phy],PHY0            ; the usual address, then the rest
        call .chk
        jnc  .r
        mov  byte [phy],0
.l:     call .chk
        jnc  .r
        inc  byte [phy]
        cmp  byte [phy],32
        jb   .l
        stc
.r:     ret
.chk:   mov  al,1
        call miird
        or   ax,ax
        jz   .no
        inc  ax
        jz   .no
        clc
        ret
.no:    stc
        ret
tries   dw 0
phy     db 0
m_down  db ': no link (check the cable)$'
m_100f  db ': 100 Mb/s, full duplex$'
m_100h  db ': 100 Mb/s, half duplex$'
m_10f   db ': 10 Mb/s, full duplex$'
m_half  db ': half duplex$'
