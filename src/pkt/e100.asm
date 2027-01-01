; E100P - packet driver for the Intel EtherExpress PRO/100 (82557/8/9, ICH; PCI)
%define DRVNAME 'Intel PRO/100'
%define DRVTYPE 0x71
%define IOBAR 1
NRX       equ 16                ; 8 cannot hold a TCP window split into 576 B frames
CFG       equ 0C00h             ; configuration block / station address block (30 B)
TCB       equ 0C20h             ; 16 B header, the frame right behind it
TXBUF     equ TCB+16
RFD       equ 1240h             ; NRX * (16 B header + 1520 B data)
RFDLEN    equ 1536
INIT_BASE equ RFD+NRX*RFDLEN
%include "core.inc"

; CSR: 0 status, 1 acknowledge, 2 command, 3 mask, 4 pointer, 8 PORT, 0Eh EEPROM, 10h MDI
CUSTART   equ 10h
RUSTART   equ 01h
RUABORT   equ 04h
INTMASK   equ 0ACh              ; left enabled: FR (frame) and RNR (no buffers)

; AL = command, EBX = physical pointer (only for start/base)
scb:    mov  ah,al
        call scbwait
        mov  dx,[io]
        add  dx,4
        xchg eax,ebx
        out  dx,eax
        xchg eax,ebx
        sub  dx,2
        mov  al,ah
        out  dx,al
        ret
scbwait:push cx                 ; did the card take the previous command?
        push ax
        mov  dx,[io]
        add  dx,2
        xor  cx,cx
.w:     in   al,dx
        or   al,al
        jz   .k
        in   al,61h
        loop .w
.k:     pop  ax
        pop  cx
        ret

hw_irqcheck:
        mov  dx,[io]
        in   ax,dx
        cmp  ah,0FFh            ; the card is gone
        je   .no
        cmp  ah,1
        ret                     ; CF=1 when AH=0
.no:    stc
        ret

hw_isr: mov  bp,32
.again: mov  dx,[io]
        inc  dx
        in   al,dx
        or   al,al
        jz   .end
        out  dx,al              ; acknowledge everything visible
        call rxring
        mov  dx,[io]            ; receiver stopped? (RUS != Ready)
        in   al,dx
        and  al,3Ch
        cmp  al,10h
        je   .nx
        call rustart
.nx:    dec  bp
        jnz  .again
.end:   ret

rustart:mov  bx,[rxcur]
        mov  word [bx],0
        movzx ebx,bx
        add  ebx,[segphys]
        mov  al,RUSTART
        jmp  scb

rxring: mov  bx,[rxcur]
        mov  ax,[bx]
        test ah,80h
        jz   .end
        test ah,20h             ; OK
        jz   .bad
        mov  cx,[bx+12]
        and  cx,3FFFh
        cmp  cx,14
        jb   .bad
        cmp  cx,1514
        ja   .bad
        lea  si,[bx+16]
        call deliver
        jmp  .next
.bad:   inc  dword [st_ine]
.next:  mov  bx,[rxcur]
        mov  di,bx              ; DI = previous descriptor (it has the end marker)
        sub  di,RFDLEN
        cmp  bx,RFD
        jne  .p
        mov  di,RFD+(NRX-1)*RFDLEN
.p:     mov  word [bx+12],0
        mov  word [bx+2],8000h  ; new end of the list
        mov  word [bx],0
        mov  word [di+2],0
        add  bx,RFDLEN
        cmp  bx,INIT_BASE
        jb   .s
        mov  bx,RFD
.s:     mov  [rxcur],bx
        jmp  rxring
.end:   ret

; waits for the previous transmit unit command to end
hw_txwait:
        push cx
        mov  dx,[io]
        xor  cx,cx
.w:     in   al,dx
        test al,0C0h            ; CU idle
        jnz  .b
        call scbwait
        cmp  byte [cuwait],0
        je   .ok
        mov  bx,[cublk]
        test byte [bx+1],80h    ; block done
        jnz  .ok
        mov  dx,[io]
.b:     in   al,61h
        loop .w
        inc  dword [st_oute]
.ok:    mov  byte [cuwait],0
        pop  cx
        ret

; BX = command block, AX = command; starts the CU
cugo:   mov  word [bx],0
        or   ax,8000h           ; last in the list
        mov  [bx+2],ax
        mov  dword [bx+4],-1
        mov  [cublk],bx
        mov  byte [cuwait],1
        movzx ebx,bx
        add  ebx,[segphys]
        mov  al,CUSTART
        jmp  scb

hw_txgo:mov  bx,TCB             ; CX = length
        mov  dword [bx+8],-1    ; simple mode: data behind the header
        or   cx,8000h
        mov  [bx+12],cx
        mov  word [bx+14],0E0h  ; transmit only once the whole frame is there
        mov  ax,4
        jmp  cugo

; receive filter through the Configure block; CX = mode 1..6
hw_setmode:
        mov  al,48h
        mov  ah,05h
        cmp  cx,3
        jae  .b
        or   al,2               ; without broadcasts
.b:     cmp  cx,4
        jb   .m
        or   ah,8               ; all multicast
.m:     cmp  cx,6
        jne  .p
        or   al,1               ; promiscuous
.p:     mov  [cfgdata+15],al
        mov  [cfgdata+21],ah
sendcfg:call hw_txwait
        mov  si,cfgdata
        mov  di,CFG+8
        mov  cx,11
        rep  movsw
        mov  bx,CFG
        mov  ax,2
        call cugo
        jmp  hw_txwait

hw_stop:mov  dx,[io]
        add  dx,3
        mov  al,1               ; mask all interrupts
        out  dx,al
        mov  al,RUABORT
        call scb
        call scbwait
hwreset:mov  eax,2              ; selective reset, then a full one
        call .port
        xor  eax,eax
        call .port
        mov  dx,[io]
        add  dx,3
        mov  al,1
        out  dx,al
        ret
.port:  mov  dx,[io]
        add  dx,8
        out  dx,eax
        mov  cx,40
.d:     in   al,61h
        loop .d
        ret

segphys dd 0
rxcur   dw RFD
cublk   dw 0
cuwait  db 0
cfgdata db 22,8,0,0,0,80h,32h,3,1,0,2Eh,0,60h,0,0F2h,48h,0,40h,0F2h,80h,3Fh,5
res_end:
        times -((res_end-$$+100h) > CFG) db 0   ; build error when the code runs into the buffers

%include "load.inc"
%include "pci.inc"
PHY0 equ 1
%include "mii.inc"

hw_probe:
        xor  eax,eax
        mov  ax,cs
        shl  eax,4
        mov  [segphys],eax
        call hwreset
        mov  cx,2
        call delay_ms
        call eesize
        xor  bx,bx
        mov  di,mac
.r:     call eeread
        stosw
        inc  bx
        cmp  bx,3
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

; --- EEPROM 93C46/93C66 (6 or 8 address bits) ---
eestart:mov  dx,[io]            ; CS + start bit + "read"
        add  dx,0Eh
        mov  ax,2
        out  dx,ax
        call eedly
        mov  si,6               ; 110b
        mov  cx,3
.b:     mov  ax,si
        shr  al,2
        and  al,1
        call eebit
        shl  si,1
        loop .b
        ret
eebit:  shl  al,2               ; AL = bit -> AL = bit from the EEPROM
        or   al,2
        xor  ah,ah
        out  dx,ax
        call eedly
        or   al,1
        out  dx,ax
        call eedly
        push ax
        in   ax,dx
        shr  al,3
        and  al,1
        mov  [eebitv],al
        pop  ax
        and  al,~1
        out  dx,ax
        call eedly
        mov  al,[eebitv]
        ret
eedly:  push ax
        in   al,61h
        in   al,61h
        in   al,61h
        in   al,61h
        pop  ax
        ret
eesize: call eestart            ; after the last address bit the EEPROM outputs 0
        mov  byte [eebits],0
.l:     xor  al,al
        call eebit
        inc  byte [eebits]
        or   al,al
        jz   .e
        cmp  byte [eebits],8
        jb   .l
.e:     jmp  eestop
eestop: xor  ax,ax
        out  dx,ax
        jmp  eedly
eeread: push cx                 ; BX = word -> AX
        call eestart
        movzx cx,byte [eebits]
        push cx
        mov  ax,16
        sub  ax,cx
        mov  cx,ax
        mov  si,bx
        shl  si,cl
        pop  cx
.a:     mov  ax,si
        shr  ax,15
        call eebit
        shl  si,1
        loop .a
        mov  cx,16
.d:     xor  al,al
        call eebit
        shr  al,1
        rcl  si,1
        loop .d
        call eestop
        mov  ax,si
        pop  cx
        ret

; AL = PHY register -> AX
miird:  push cx
        movzx eax,al
        shl  eax,16
        movzx ecx,byte [phy]
        shl  ecx,21
        or   eax,ecx
        or   eax,08000000h
        mov  dx,[io]
        add  dx,10h
        out  dx,eax
        xor  cx,cx
.w:     in   al,61h
        in   eax,dx
        test eax,10000000h
        jnz  .k
        loop .w
        mov  ax,-1
.k:     pop  cx
        ret
hw_fulldup:
        or   byte [cfgdata+19],40h
        ret

hw_init:
        mov  dx,m_link
        call print
        call miilink
        xor  ebx,ebx
        mov  al,6               ; RU base = 0
        call scb
        xor  ebx,ebx
        mov  al,60h             ; CU base = 0
        call scb
        mov  si,mac             ; station address
        mov  di,CFG+8
        mov  cx,3
        rep  movsw
        mov  bx,CFG
        mov  ax,1
        call cugo
        call hw_txwait
        test byte [CFG+1],20h
        jz   .bad
        mov  cx,3
        call hw_setmode
        test byte [CFG+1],20h
        jz   .bad
        mov  di,RFD             ; receive ring
        mov  eax,[segphys]
        add  eax,RFD
        mov  cx,NRX
.d:     add  eax,RFDLEN
        mov  dword [di],0
        mov  [di+4],eax
        mov  dword [di+8],-1
        mov  dword [di+12],1520<<16
        add  di,RFDLEN
        loop .d
        sub  eax,NRX*RFDLEN
        mov  [RFD+(NRX-1)*RFDLEN+4],eax
        mov  word [RFD+(NRX-1)*RFDLEN+2],8000h
        clc
        ret
.bad:   mov  dx,m_cfg
        stc
        ret

hw_start:
        mov  dx,[io]
        inc  dx
        mov  al,0FFh
        out  dx,al
        call rustart
        call scbwait
        mov  dx,[io]
        add  dx,3
        mov  al,INTMASK
        out  dx,al
        ret

eebits  db 0
eebitv  db 0
m_help  db 'Usage: E100P [0x60] [/n:card|/d:PCIaddr] [/u]',13,10,'$'
m_eeprom db 13,10,'Error: cannot read the card EEPROM.',13,10,'$'
m_cfg   db 13,10,'Error: the card rejected its configuration (bus mastering?).',13,10,'$'
m_link  db 13,10,'Link$'
align 2
mediatab dw 0,0
pcitab: dw 8086h,1229h,0,n1229, 8086h,1209h,0,n1209, 8086h,1030h,0,n1030, 8086h,1029h,0,n1229
        dw 8086h,1031h,0,nich, 8086h,1032h,0,nich, 8086h,1033h,0,nich, 8086h,1034h,0,nich
        dw 8086h,1038h,0,nich, 8086h,1039h,0,nich, 8086h,103Ah,0,nich, 8086h,103Bh,0,nich
        dw 8086h,103Ch,0,nich, 8086h,103Dh,0,nich, 8086h,103Eh,0,nich, 8086h,2449h,0,nich
        dw 8086h,2459h,0,nich, 8086h,245Dh,0,nich, 0
n1229   db 'PRO/100 (82557/82558/82559)$'
n1209   db '82559ER$'
n1030   db 'InBusiness 10/100 (82559)$'
nich    db 'PRO/100 VE/VM (ICH)$'
init_end:
