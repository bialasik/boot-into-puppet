; E1000P - packet driver for the Intel PRO/1000 (82543, 82544, 82540, 82545, 82546, 82541, 82547; copper; PCI)
; Registers through the IOADDR/IODATA ports; when the card has none (82543) or they do not work, through memory
; above 1 MB, with the FS segment extended to 4 GB for the duration of each access.
%define DRVNAME 'Intel PRO/1000'
%define DRVTYPE 0x72
%define IOOPT
%define PCICMD 7
%define MMIO
NRING     equ 8                 ; 8 descriptors each (smallest ring allowed, 128 B)
TXRING    equ 0C00h
RXRING    equ TXRING+NRING*16
TXBUF     equ RXRING+NRING*16
RXBUF     equ TXBUF+1536
INIT_BASE equ RXBUF+NRING*1536
%include "core.inc"
R_CTRL    equ 0
R_STATUS  equ 8
R_EECD    equ 10h
R_CTRLX   equ 18h
R_MDIC    equ 20h
R_ICR     equ 0C0h
R_ICS     equ 0C8h
R_IMS     equ 0D0h
R_IMC     equ 0D8h
R_RCTL    equ 100h
R_TCTL    equ 400h
R_TIPG    equ 410h
R_RDBAL   equ 2800h
R_RDT     equ 2818h
R_TDBAL   equ 3800h
R_TDH     equ 3810h
R_TDT     equ 3818h
R_MTA     equ 5200h
R_RAL     equ 5400h
R_MANC    equ 5820h
TCTL_ON   equ 010400FAh         ; EN, PSP, CT=15, COLD=64, RTLC
INTS      equ 0D0h              ; RXT0 | RXO | RXDMT0

; BX = register, EAX = value; the others are preserved
rd:     pushf
        cli
        cmp  byte [mmio],0
        jne  .m
        push dx
        mov  dx,[io]
        movzx eax,bx
        out  dx,eax
        add  dx,4
        in   eax,dx
        pop  dx
        popf
        ret
.m:     push fs
        call flat
        push ebx
        movzx ebx,bx
        add  ebx,[membase]
        mov  eax,[fs:ebx]
        pop  ebx
        pop  fs
        popf
        ret
wr:     pushf
        cli
        cmp  byte [mmio],0
        jne  .m
        push dx
        push eax
        mov  dx,[io]
        movzx eax,bx
        out  dx,eax
        pop  eax
        add  dx,4
        out  dx,eax
        pop  dx
        popf
        ret
.m:     push fs
        call flat
        push ebx
        movzx ebx,bx
        add  ebx,[membase]
        mov  [fs:ebx],eax
        pop  ebx
        pop  fs
        popf
        ret
flat:   push eax                ; FS = all 4 GB from zero; interrupts are off
        sgdt [oldgdt]
        o32  lgdt [gdtr]
        mov  eax,cr0
        or   al,1
        mov  cr0,eax
        jmp  short .p
.p:     push word 8
        pop  fs
        and  al,0FEh
        mov  cr0,eax
        jmp  short .r
.r:     o32  lgdt [oldgdt]
        push word 0
        pop  fs
        pop  eax
        ret

hw_irqcheck:                    ; reading ICR clears the causes and releases the line
        mov  bx,R_ICR
        call rd
        cmp  eax,-1
        je   .no
        test al,INTS
        jnz  .r                 ; CF=0
.no:    stc
.r:     ret

hw_isr: mov  bp,64
.l:     mov  bx,[rxcur]
        test byte [bx+12],1     ; DD
        jz   .end
        test byte [bx+12],2     ; whole frame in one buffer
        jz   .bad
        cmp  byte [bx+13],0
        jne  .bad
        mov  cx,[bx+8]
        sub  cx,4               ; without the CRC
        cmp  cx,14
        jb   .bad
        cmp  cx,1514
        ja   .bad
        call rxbuf
        call deliver
        jmp  .next
.bad:   inc  dword [st_ine]
.next:  mov  bx,[rxcur]
        call rxarm
        mov  ax,bx              ; give this descriptor back to the card
        sub  ax,RXRING
        shr  ax,4
        add  bx,16
        cmp  bx,RXRING+NRING*16
        jb   .s
        mov  bx,RXRING
.s:     mov  [rxcur],bx
        movzx eax,ax
        mov  bx,R_RDT
        call wr
        dec  bp
        jnz  .l
        mov  bx,R_ICS           ; heavy traffic: finish in the next interrupt
        mov  eax,80h
        jmp  wr
.end:   ret
rxbuf:  mov  ax,bx              ; BX = descriptor -> SI = buffer
        sub  ax,RXRING
        imul si,ax,1536/16
        add  si,RXBUF
        ret
rxarm:  call rxbuf
        movzx eax,si
        add  eax,[segphys]
        mov  [bx],eax
        xor  eax,eax
        mov  [bx+4],eax
        mov  [bx+8],eax
        mov  [bx+12],eax
        ret

; waits until the card has sent the previous frame
hw_txwait:
        push cx
        mov  bx,[txlast]
        xor  cx,cx
.w:     test byte [bx+12],1
        jnz  .ok
        in   al,61h
        loop .w
        inc  dword [st_oute]    ; not going out (no link): empty the ring
        pushf
        cli
        call txinit
        popf
.ok:    pop  cx
        ret
txinit: mov  eax,TCTL_ON & ~2
        mov  bx,R_TCTL
        call wr
        xor  eax,eax
        mov  bx,R_TDH
        call wr
        mov  bx,R_TDT
        call wr
        mov  word [txcur],TXRING
        mov  word [txlast],TXRING
        mov  byte [TXRING+12],1
        mov  eax,TCTL_ON
        mov  bx,R_TCTL
        jmp  wr

hw_txgo:mov  bx,[txcur]         ; CX = length
        mov  eax,[segphys]
        add  eax,TXBUF
        mov  [bx],eax
        movzx ecx,cx
        or   ecx,0B000000h      ; EOP, CRC, report when sent
        mov  [bx+8],ecx
        xor  eax,eax
        mov  [bx+4],eax
        mov  [bx+12],eax
        mov  [txlast],bx
        add  bx,16
        cmp  bx,TXRING+NRING*16
        jb   .s
        mov  bx,TXRING
.s:     mov  [txcur],bx
        mov  ax,bx
        sub  ax,TXRING
        shr  ax,4
        mov  bx,R_TDT
        jmp  wr

hw_setmode:                     ; CX = mode 1..6
        mov  bx,cx
        add  bx,bx
        movzx eax,word [bx+.tab-2]
        mov  bx,R_RCTL
        jmp  wr
.tab    dw 0,2,8002h,8012h,8012h,801Ah

hw_stop:mov  eax,-1
        mov  bx,R_IMC
        call wr
        xor  eax,eax
        mov  bx,R_RCTL
        call wr
        mov  al,8
        mov  bx,R_TCTL
        call wr
        mov  cx,1000            ; let DMA finish
.d:     in   al,61h
        loop .d
        mov  bx,R_CTRL
        call rd
        or   eax,4000000h       ; RST
        mov  bx,[rstreg]
        call wr
        mov  cx,3000
.d2:    in   al,61h
        loop .d2
        mov  eax,-1
        mov  bx,R_IMC
        call wr
        mov  bx,R_ICR
        jmp  rd

align 8
gdt     dq 0
        dw 0FFFFh,0
        db 0,92h,0CFh,0
gdtr    dw 15
gdtbase dd 0
oldgdt  times 6 db 0
align 4
segphys dd 0
membase dd 0
rxcur   dw RXRING
txcur   dw TXRING
txlast  dw TXRING
rstreg  dw R_CTRL
mmio    db 0
res_end:
        times -((res_end-$$+100h) > TXRING) db 0 ; build error when the code runs into the buffers

%include "load.inc"
%include "pci.inc"
PHY0 equ 1
%include "mii.inc"

; set the EAX bits in register BX
setbits:push edx
        mov  edx,eax
        call rd
        or   eax,edx
        pop  edx
        jmp  wr

; CF=0 when the registers answer through the chosen path
regtest:mov  bx,R_MTA
        mov  eax,5AC28001h
        call wr
        call rd
        cmp  eax,5AC28001h
        jne  .no
        xor  eax,eax
        call wr
        call rd
        or   eax,eax
        jnz  .no
        clc
        ret
.no:    stc
        ret

access: cmp  word [io],0
        je   .mem
        call regtest
        jnc  .r
.mem:   mov  byte [mmio],1
        mov  eax,[pcisave]
        mov  dx,m_nomem
        test al,1
        jnz  .bad
        test al,4               ; 64-bit address above 4 GB
        jz   .lo
        cmp  dword [pcisave+4],0
        jne  .bad
.lo:    and  al,0F0h
        jz   .nz
.nz:    or   eax,eax
        jz   .bad
        mov  [membase],eax
        smsw ax                 ; EMM386 and the like
        mov  dx,m_v86
        test al,1
        jnz  .bad
        call regtest
        jnc  .r
        mov  ax,4300h           ; maybe the A20 line is off
        int  2Fh
        cmp  al,80h
        jne  .nox
        push es
        mov  ax,4310h
        int  2Fh
        mov  [xms],bx
        mov  [xms+2],es
        pop  es
        mov  ah,5
        call far [xms]
.nox:   call regtest
        mov  dx,m_nomem
.r:     ret
.bad:   stc
        ret

hw_probe:
        xor  eax,eax
        mov  ax,cs
        shl  eax,4
        mov  [segphys],eax
        add  eax,gdt
        mov  [gdtbase],eax
        mov  bx,[card]
        mov  al,[bx+4]
        mov  [mac_t],al
        cmp  al,5
        jne  .rst
        mov  word [rstreg],4    ; shadow of the CTRL register
.rst:   cmp  al,1
        jne  .acc
        mov  word [io],0        ; the 82543 has no ports
.acc:   call access
        jc   .r
        call hw_stop
        mov  cx,20              ; load settings from EEPROM
        call delay_ms
        cmp  byte [mac_t],3
        jae  .new
        mov  bx,R_CTRLX
        mov  eax,2000h
        call setbits
        mov  cx,10
        call delay_ms
        jmp  .mac
.new:   mov  bx,R_MANC          ; the card must not answer ARP itself
        call rd
        and  eax,~2000h
        call wr
.mac:   mov  eax,-1
        mov  bx,R_IMC
        call wr
%ifndef EETEST
        mov  bx,R_RAL           ; address loaded by the card
        call rd
        mov  [mac],eax
        mov  bx,R_RAL+4
        call rd
        mov  [mac+4],ax
        or   eax,eax
        jns  .ee
        call macok
        jnc  .r
%endif
.ee:    call eemac
        jc   .bad
        call macok
        jnc  .r
.bad:   mov  dx,m_eeprom
        stc
.r:     ret
macok:  test byte [mac],1
        jnz  .no
        mov  ax,[mac]
        or   ax,[mac+2]
        or   ax,[mac+4]
        jz   .no
        clc
        ret
.no:    stc
        ret

; MAC straight from the Microwire EEPROM (93C46/93C66); the 82541/82547 have SPI
eemac:  cmp  byte [mac_t],4
        je   .no
        mov  bx,R_EECD
        mov  byte [eebits],6
        cmp  byte [mac_t],3
        jb   .go
        mov  eax,40h            ; request access
        call setbits
        mov  cx,100
.g:     call rd
        test al,80h
        jnz  .gr
        push cx
        mov  cx,1
        call delay_ms
        pop  cx
        loop .g
        jmp  .no
.gr:    test ah,2
        jz   .go
        mov  byte [eebits],8
.go:    xor  bp,bp
        mov  di,mac
.w:     call rd
        and  al,~7
        or   al,2               ; CS
        call wr
        mov  si,0C000h          ; 110b
        mov  cx,3
        call .out
        mov  cx,16
        sub  cl,[eebits]
        mov  si,bp
        shl  si,cl
        mov  cl,[eebits]
        call .out
        mov  cx,16
.in:    call rd
        or   al,1
        call wr
        call .dly
        call rd
        shr  al,4               ; CF = DO
        rcl  si,1
        call rd
        and  al,~5
        call wr
        call .dly
        loop .in
        mov  ax,si
        stosw
        call rd
        and  al,~7
        call wr
        call .dly
        inc  bp
        cmp  bp,3
        jb   .w
        call rd                 ; release access
        and  al,~40h
        call wr
        clc
        ret
.no:    stc
        ret
.out:   call rd                 ; CX top bits of SI
        and  al,~5
        shl  si,1
        jnc  .o0
        or   al,4
.o0:    call wr
        call .dly
        or   al,1
        call wr
        call .dly
        and  al,~1
        call wr
        call .dly
        loop .out
        ret
.dly:   push cx
        push ax
        mov  cx,50
.d:     in   al,61h
        loop .d
        pop  ax
        pop  cx
        ret

; AL = PHY register -> AX (FFFFh when there is no answer)
miird:  push bx
        push cx
        push edx
        movzx edx,al
        cmp  byte [mac_t],1
        je   .bb
        shl  edx,16
        or   edx,8000000h
        call mdic
        jmp  .r
.bb:    movzx eax,byte [phy]
        shl  eax,5
        or   edx,eax
        or   edx,1800h          ; 01 10 phy reg
        call bbstart
        shl  edx,18
        mov  cx,14
        call bbout
        mov  bx,R_CTRL
        call rd
        and  eax,~1100000h      ; MDIO as an input
        call wr
        call bbclk
        mov  cx,16
.in:    or   eax,200000h
        call wr
        call bbdly
        call rd
        bt   eax,20
        rcl  dx,1
        and  eax,~200000h
        call wr
        call bbdly
        loop .in
        call bbclk
        mov  ax,dx
.r:     pop  edx
        pop  cx
        pop  bx
        ret
; AL = PHY register, DX = value
miiwr:  push bx
        push cx
        push edx
        movzx edx,dx
        movzx eax,al
        cmp  byte [mac_t],1
        je   .bb
        shl  eax,16
        or   edx,eax
        or   edx,4000000h
        call mdic
        jmp  miird.r
.bb:    shl  eax,18
        or   edx,eax
        movzx eax,byte [phy]
        shl  eax,23
        or   edx,eax
        or   edx,50020000h      ; 01 01 phy reg 10 data
        call bbstart
        mov  cx,32
        call bbout
        jmp  miird.r
mdic:   movzx eax,byte [phy]
        shl  eax,21
        or   eax,edx
        mov  bx,R_MDIC
        call wr
        mov  cx,200
.w:     call bbdly
        call rd
        test eax,10000000h
        jnz  .k
        loop .w
.e:     mov  ax,-1
        ret
.k:     test eax,40000000h
        jnz  .e
        ret
; 82543: MDIO on software controlled pins (CTRL bits)
bbstart:push edx
        mov  edx,-1
        mov  cx,32
        call bbout
        pop  edx
        ret
bbout:  mov  bx,R_CTRL          ; CX top bits of EDX
        call rd
        or   eax,3000000h
.b:     and  eax,~100000h
        shl  edx,1
        jnc  .z
        or   eax,100000h
.z:     call wr
        call bbdly
        call bbclk
        loop .b
        ret
bbclk:  or   eax,200000h
        call wr
        call bbdly
        and  eax,~200000h
        call wr
bbdly:  push cx
        push ax
        mov  cx,20
.d:     in   al,61h
        loop .d
        pop  ax
        pop  cx
        ret

hw_init:
        mov  bx,R_MTA           ; multicast filter and the remaining addresses: empty
        mov  cx,128
        xor  eax,eax
.mta:   call wr
        add  bx,4
        loop .mta
        mov  bx,R_RAL+8
        mov  cx,30
.ra:    call wr
        add  bx,4
        loop .ra
        mov  eax,[mac]
        mov  bx,R_RAL
        call wr
        movzx eax,word [mac+4]
        or   eax,80000000h
        mov  bx,R_RAL+4
        call wr
        mov  si,.regs
.reg:   lodsw
        cmp  ax,-1
        je   .rings
        mov  bx,ax
        lodsd
        call wr
        jmp  .reg
.regs   dw 2Ch,0,0, 30h,0,0, 170h,0,0, 5800h,0,0, R_TIPG,2008h,60h          ; no flow control
        dw 2820h,0,0, 2804h,0,0, 2808h,NRING*16,0, 2810h,0,0, R_RDT,0,0
        dw 3804h,0,0, 3808h,NRING*16,0, -1
.rings: mov  eax,[segphys]
        add  eax,RXRING
        mov  bx,R_RDBAL
        call wr
        mov  eax,[segphys]
        add  eax,TXRING
        mov  bx,R_TDBAL
        call wr
        mov  bx,RXRING
.d:     call rxarm
        add  bx,16
        cmp  bx,RXRING+NRING*16
        jb   .d
        call link
        call txinit
        clc
        ret

hw_start:
        mov  bx,R_ICR
        call rd
        mov  cx,3
        call hw_setmode
        mov  eax,NRING-1
        mov  bx,R_RDT
        call wr
        mov  eax,INTS
        mov  bx,R_IMS
        jmp  wr

; PHY: reset, 10/100/1000 autonegotiation, speed
link:   mov  dx,m_link
        call print
        mov  bx,R_CTRL
        call rd
        cmp  byte [mac_t],1
        je   .old
        or   eax,40h            ; SLU; the PHY supplies the speed
        and  eax,~1800h
        call wr
        cmp  byte [mac_t],4     ; after a PHY reset the 82541/47 needs a long procedure: leave it alone
        je   .find
        or   eax,80000000h
        call wr
        mov  cx,12
        call delay_ms
        and  eax,7FFFFFFFh
        call wr
        jmp  .rdy
.old:   or   eax,1840h
        call wr
        mov  bx,R_CTRLX
        call rd
        or   eax,100h           ; PHY reset through SDP4
        and  eax,~10h
        call wr
        mov  cx,12
        call delay_ms
        or   eax,10h
        call wr
.rdy:   mov  cx,20
        call delay_ms
.find:  call findphy
        jc   miilink.down
        mov  al,2
        call miird
        cmp  ax,141h            ; Marvell 88E10xx
        jne  .an
        mov  al,16
        call miird
        and  ax,~2
        or   ax,860h            ; automatic crossover, CRS on transmit
        mov  dx,ax
        mov  al,16
        call miiwr
        mov  al,20
        call miird
        or   ax,70h             ; TX_CLK 25 MHz
        mov  dx,ax
        mov  al,20
        call miiwr
        xor  al,al
        mov  dx,9140h
        call miiwr
        mov  cx,20
        call delay_ms
.an:    mov  al,4
        mov  dx,1E1h
        call miiwr
        mov  al,9
        mov  dx,200h            ; 1000 Mb/s in full duplex only
        call miiwr
        xor  al,al
        mov  dx,1200h
        call miiwr
        call biostick           ; up to 6 s for autonegotiation, by the BIOS clock
        mov  [tries],ax
.w:     mov  cx,100
        call delay_ms
        mov  al,1
        call miird
        mov  al,1
        call miird
        and  al,24h
        cmp  al,24h
        je   .up
        push ax
        call biostick
        sub  ax,[tries]
        cmp  ax,110
        pop  ax
        jb   .w
        test al,4
        jz   miilink.down
.up:    cmp  byte [mac_t],1
        jne  .st
        mov  al,17              ; 82543: copy the speed from the PHY to the MAC
        call miird
        mov  cx,ax
        mov  bx,R_CTRL
        call rd
        and  eax,~381h
        or   eax,1840h
        test ch,20h
        jz   .hd
        or   al,1
.hd:    test ch,80h
        jz   .n1000
        or   ah,2
        jmp  .spd
.n1000: test ch,40h
        jz   .spd
        or   ah,1
.spd:   call wr
.st:    mov  cx,10
        call delay_ms
        mov  bx,R_STATUS
        call rd
        mov  dx,m_1000
        test al,80h
        jnz  .p
        mov  dx,m_100f
        test al,41h
        jpe  .both
        mov  dx,m_100h
        test al,40h
        jnz  .p
        mov  dx,m_10f
        test al,1
        jnz  .p
        mov  dx,m_half
        jmp  .p
.both:  test al,40h             ; both bits: 100 full; none: 10 half
        jnz  .p
        mov  dx,m_half
.p:     jmp  print
hw_fulldup:
        ret
biostick:push es
        xor  ax,ax
        mov  es,ax
        mov  ax,[es:46Ch]
        pop  es
        ret

eebits  db 6
mac_t   db 0
align 2
xms     dd 0
mediatab dw 0,0
m_help  db 'Usage: E1000P [0x60] [/n:card|/d:PCIaddr] [/u]',13,10,'$'
m_eeprom db 13,10,'Error: cannot read the card EEPROM.',13,10,'$'
m_nomem db 13,10,'Error: cannot reach the card registers.',13,10,'$'
m_v86   db 13,10,'Error: this card does not work under EMM386.',13,10,'$'
m_link  db 13,10,'Link$'
m_1000  db ': 1000 Mb/s$'
align 2
; flags: 1 = 82543, 2 = 82544, 3 = 82540/45/46, 4 = 82541/47, 5 = 82545GM/46GB
pcitab: dw 8086h,1004h,1,n43, 8086h,1008h,2,n44, 8086h,100Ch,2,n44, 8086h,100Dh,2,n44
        dw 8086h,100Eh,3,n40, 8086h,1015h,3,n40, 8086h,1016h,3,n40, 8086h,1017h,3,n40, 8086h,101Eh,3,n40
        dw 8086h,100Fh,3,n45, 8086h,1010h,3,n46, 8086h,101Dh,3,n46, 8086h,1026h,5,n45, 8086h,1079h,5,n46
        dw 8086h,1013h,4,n41, 8086h,1014h,4,n41, 8086h,1018h,4,n41, 8086h,1076h,4,n41, 8086h,1077h,4,n41
        dw 8086h,1078h,4,n41, 8086h,107Ch,4,n41, 8086h,1019h,4,n47, 8086h,101Ah,4,n47, 8086h,1075h,4,n47, 0
n43     db 'PRO/1000 T (82543)$'
n44     db 'PRO/1000 T/XT (82544)$'
n40     db 'PRO/1000 MT Desktop (82540)$'
n45     db 'PRO/1000 MT (82545)$'
n46     db 'PRO/1000 MT Dual (82546)$'
n41     db 'PRO/1000 GT/MT (82541)$'
n47     db 'PRO/1000 CT (82547)$'
init_end:
