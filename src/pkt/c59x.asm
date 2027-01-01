; C59XPKT - packet driver for the 3Com 3C590/3C595 (PCI) and 3C592/3C597 (EISA), the "Vortex" chip,
; and the 3C515 (ISA, "Corkscrew"), which has the same registers and a separate bridge at I/O+2000h
; Frames go through I/O ports, without DMA: bus mastering is not needed.
%define DRVNAME '3Com 3C59x'
%define DRVTYPE 0x6F
%define IOBAR 0
%define PIO
%define HAVE_EISA
%define HAVE_ISA
; resident memory layout
TXBUF     equ 0C00h
RXBUF     equ TXBUF+1536
INIT_BASE equ RXBUF+1536
%include "core.inc"
%include "el3.inc"
C_RXDISC  equ 4000h
C_COAXOFF equ 0B800h
INTS      equ 16h               ; RxComplete | TxComplete | HostError
; window 1 is always visible at 10h
R_FIFO    equ 10h
R_RXSTAT  equ 18h
R_TXSTAT  equ 1Bh
R_TXFREE  equ 1Ch

hw_isr: mov  bp,32
.again: mov  dx,[io]
        add  dx,0Eh
        in   ax,dx
        test al,INTS
        jz   .done
        mov  bx,ax
        test bl,4
        jz   .rx
        call txstatus
.rx:    test bl,2               ; FIFO overrun: restart both directions
        jz   .r
        inc  dword [st_ine]
        mov  si,.reset
        call hw_stop.l
        mov  cx,[rxmode]
        call hw_setmode
.r:     call rxfifo
        dec  bp
        jnz  .again
.done:
%ifdef WIDEN                     ; for testing only: widens the moment in which a frame can arrive unnoticed
        mov  cx,WIDEN
.widen:  in   al,61h
        loop .widen
%endif
        mov  ax,C_INTEN         ; On ISA an interrupt is an edge. A frame that arrived after the last check would not
        call cmd                ; produce one, because the line would stay high all the time. So first the mask goes down,
        mov  ax,C_ACK+69h       ; then the acknowledgement (latch, TxAvailable, RxEarly, IntRequested), and finally
        call cmd                ; the mask comes back: if anything is left, the line rises again.
        mov  ax,C_INTEN+INTS
        jmp  cmd
.reset  dw C_TXRESET,C_RXRESET+4,C_TXTHR+7FFh,C_RXON,C_TXON,-1

rxfifo: mov  dx,[io]
        add  dx,R_RXSTAT
        in   ax,dx
        cmp  ax,0               ; 0 = empty, bit 15 = frame still arriving
        jle  .end
        test ah,40h
        jnz  .bad
        mov  cx,ax
        and  cx,1FFFh
        cmp  cx,14
        jb   .bad
        cmp  cx,1514
        ja   .bad
        push cx
        add  cx,3
        shr  cx,2
        mov  di,RXBUF
        mov  dx,[io]
        add  dx,R_FIFO
        rep  insd
        mov  ax,C_RXDISC        ; free the frame before handing it up
        call cmdw
        pop  cx
        mov  si,RXBUF
        call deliver
        jmp  rxfifo
.bad:   inc  dword [st_ine]
        mov  ax,C_RXDISC
        call cmdw
        jmp  rxfifo
.end:   ret

; waits until the whole frame fits in the FIFO
hw_txwait:
        push cx
        mov  dx,[io]
        add  dx,R_TXFREE
        xor  cx,cx
.w:     in   ax,dx
        cmp  ax,1520
        jae  .ok
        in   al,61h
        loop .w
        inc  dword [st_oute]    ; transmitter stuck
        pushf
        cli
        push si
        mov  si,.reset
        call hw_stop.l
        pop  si
        popf
.ok:    pop  cx
        ret
.reset  dw C_TXRESET,C_TXTHR+7FFh,C_TXON,-1

; CX = length of the frame in TXBUF
hw_txgo:mov  dx,[io]
        add  dx,R_FIFO
        movzx eax,cx            ; header: length, no interrupt after sending
        out  dx,eax
        add  cx,3
        shr  cx,2
        mov  si,TXBUF
        rep  outsd
        ret

stopseq dw C_INTEN,C_INDEN,C_RXOFF,C_TXOFF,C_TXRESET,C_RXRESET+4,C_ACK+69h,-1
res_end:
        times -((res_end-$$+100h) > TXBUF) db 0  ; build error when the code runs into the buffers

%include "load.inc"
%include "pci.inc"
PHY0 equ 24
%include "mii.inc"
%include "el3init.inc"
%include "eisa.inc"

; EISA: slot [eslot] or the first one with a supported card -> [eslot], BX = entry
eisa_find:
        call eisa_check
        mov  dx,m_nocard
        jc   .r
        mov  bx,1
.s:     mov  al,[eslot]
        or   al,al
        jz   .chk
        cmp  al,bl
        jne  .n
.chk:   call eisa_id
        jc   .n
        cmp  ax,6D50h
        jne  .n
        mov  si,eisatab
.t:     lodsw
        or   ax,ax
        jz   .n
        cmp  al,dl              ; family and model only, without the revision
        jne  .t6
        xor  ah,dh
        test ah,0F0h
        jnz  .t6
        mov  [eslot],bl
        lea  bx,[si-2]
        clc
        ret
.t6:    add  si,6
        jmp  .t
.n:     inc  bx
        cmp  bl,16
        jb   .s
        mov  dx,m_nocard
        stc
.r:     ret
; enable the card, read its IRQ from the configuration and make it level triggered
eisa_setup:
        mov  dh,[eslot]
        shl  dh,4
        xor  dl,dl
        mov  [io],dx
        add  dx,0C84h
        in   al,dx
        test al,1
        jnz  .on
        or   al,1
        out  dx,al
.on:    add  dx,5               ; ResourceConfig, bits 12-15
        in   al,dx
        shr  al,4
        mov  [irq],al
        mov  dx,m_noirq
        cmp  al,3
        jb   .bad
        movzx cx,al
        mov  dx,4D1h
        in   al,dx
        mov  ah,al
        dec  dx
        in   al,dx
        bts  ax,cx
        out  dx,al
        inc  dx
        mov  al,ah
        out  dx,al
        clc
        ret
.bad:   stc
        ret

; ISA: the card is already enabled at [isaio]; IRQ from /q: or from the bridge register
isa_setup:
        mov  dx,[isaio]
        mov  [io],dx
        add  dx,2002h
        in   ax,dx
        cmp  byte [irq],0
        jne  .q
        and  al,0Fh
        mov  [irq],al
.q:     mov  word [eecmd],200Ah
        mov  byte [eebusy],2
        mov  bx,7               ; manufacturer number
        call eeprom
        mov  dx,m_nocard
        jc   .r
        cmp  ax,6D50h
        jne  .bad
        mov  word [macword],0
        mov  dx,n5150
        call print
        mov  al,[irq]
        mov  dx,m_noirq
        cmp  al,3
        jb   .bad
        cmp  al,16
        cmc
.r:     ret
.bad:   stc
        ret

hw_probe:
        cmp  word [isaio],0     ; a reset would clear the address assigned by PnP
        jne  getmac
        xor  ax,ax              ; global reset
        call cmdw
        mov  cx,10
        call delay_ms
        jmp  getmac

hw_init:
        mov  si,.rst
        call hw_stop.l
        call setmac
        call media
        mov  si,.rst            ; start again after changing the connector
        call hw_stop.l
        clc
        ret
.rst    dw C_TXRESET,C_RXRESET+4,C_STATOFF,C_TXTHR+7FFh,-1

hw_start:
        mov  si,.seq
        jmp  hw_stop.l
.seq    dw C_FILTER+5,C_ACK+69h,C_INDEN+INTS,C_INTEN+INTS,C_RXON,C_TXON,-1

; Connector selection. The card has no autonegotiation, so every available connector is tried:
; 100TX, 100FX and 10BASE-T by the link signal, BNC and AUI with a test frame sent to ourselves.
media:  mov  al,3
        call win
        mov  dx,[io]
        in   eax,dx
        mov  [icfg],eax
        add  dx,8
        in   ax,dx
        cmp  word [isaio],0
        je   .av
        or   al,40h             ; the 3C515 always has MII
.av:    mov  [avail],al
        mov  al,[opt_m]
        cmp  al,0FEh
        jae  .auto
        call setxcvr
        call prmedia
        mov  al,[xcvr]
        cmp  al,6
        je   miilink
        cmp  al,1               ; BNC and AUI have no link signal
        je   .r
        cmp  al,3
        je   .r
        call beat
        jc   miilink.down
.r:     ret
.auto:  mov  si,.tab
.t:     lodsw                   ; AL = ResetOptions bits, AH = connector
        or   al,al
        jz   .none
        test al,[avail]
        jz   .t
        mov  al,ah
        push si
        call setxcvr
        mov  al,[xcvr]
        cmp  al,6
        je   .mii
        cmp  al,1
        je   .tx
        cmp  al,3
        je   .tx
        call beat
        jmp  .res
.tx:    call txtest
.res:   pop  si
        jnc  prmedia
        cmp  byte [xcvr],3
        jne  .t
        mov  ax,C_COAXOFF
        call cmdw
        jmp  .t
.mii:   call findphy
        pop  si
        jc   .t
        call prmedia
        jmp  miilink
.none:  mov  eax,[icfg]         ; no link anywhere: setting from EEPROM
        shr  eax,20
        and  al,7
        call setxcvr
        call prmedia
        jmp  miilink.down
.tab    db 02h,4, 04h,5, 41h,6, 08h,0, 10h,3, 20h,1, 0,0

; waits up to 2 s for a link signal; CF=1: none
beat:   mov  al,4
        call win
        mov  cx,100             ; a signal from before the switch does not count
        call delay_ms
        mov  si,38
.w:     mov  dx,[io]
        add  dx,0Ah
        in   ax,dx
        test ah,8
        jz   .n
        mov  cx,20              ; twice in a row
        call delay_ms
        in   ax,dx
        test ah,8
        jnz  .ok
.n:     mov  cx,50
        call delay_ms
        dec  si
        jnz  .w
        stc
        ret
.ok:    clc
        ret

; test frame to ourselves; CF=1 when sending reports an error or no carrier
txtest: mov  ax,0A800h          ; statistics on and cleared by reading
        call cmd
        mov  al,6
        call win
        mov  dx,[io]
        in   al,dx
        mov  ax,C_TXON
        call cmd
        mov  dx,[io]
        add  dx,R_FIFO
        mov  eax,8000h+60       ; with an interrupt = with an entry in TxStatus
        out  dx,eax
        mov  di,TXBUF
        mov  cx,2
.m:     mov  si,mac
        movsd
        movsw
        loop .m
        mov  ax,0090h           ; type 9000h: loopback test
        stosw
        xor  ax,ax
        mov  cx,23
        rep  stosw
        mov  si,TXBUF
        mov  cx,15
        rep  outsd
        mov  si,100
.w:     mov  cx,2
        call delay_ms
        mov  dx,[io]
        add  dx,R_TXSTAT
        in   al,dx
        test al,80h
        jnz  .got
        dec  si
        jnz  .w
        mov  al,3Ch             ; no answer = error
.got:   mov  ah,al
        mov  dx,[io]            ; lost carrier counter
        in   al,dx
        and  ax,3CFFh
        push ax
        mov  si,.end
        call hw_stop.l
        pop  ax
        cmp  ax,1
        cmc
        ret
.end    dw C_TXOFF,C_TXRESET,C_TXTHR+7FFh,C_STATOFF,-1

avail   db 0
m_help  db 'Usage: C59XPKT [0x60] [/m:auto|tx|tp|bnc|aui|fx|mii] [/n:card|/d:PCIaddr|/s:EISAslot|/i:ISAport [/q:IRQ]] [/u]',13,10,'$'
align 2
pcitab: dw 10B7h,5900h,0,n5900, 10B7h,5950h,0,n5950, 10B7h,5951h,0,n5951, 10B7h,5952h,0,n5952, 0
eisatab:dw 2059h,0,0,n5920, 7059h,0,0,n5970, 0
n5900   db '3C590$'
n5950   db '3C595-TX$'
n5951   db '3C595-T4$'
n5952   db '3C595-MII$'
n5920   db '3C592 (EISA)$'
n5970   db '3C597 (EISA)$'
n5150   db '3C515 (ISA)$'
init_end:
