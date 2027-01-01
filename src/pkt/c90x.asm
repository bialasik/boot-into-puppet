; C90XPKT - packet driver for the 3Com 3C900/3C905 (Boomerang, Cyclone, Tornado; PCI)
%define DRVNAME '3Com 3C90x'
%define DRVTYPE 0x70
%define IOBAR 0                 ; BAR with the I/O ports
; resident memory layout
NRX       equ 16
TXD       equ 0C00h             ; 16 B, transmit descriptor
RXD       equ 0C10h             ; NRX*16 B
TXBUF     equ RXD+NRX*16
RXBUF     equ TXBUF+1536
INIT_BASE equ RXBUF+NRX*1536
%include "core.inc"

%include "el3.inc"

C_UPSTALL equ 3000h
C_UPGO    equ 3001h
C_DNSTALL equ 3002h
C_DNGO    equ 3003h
INTS      equ 0406h             ; UpComplete | TxComplete | HostError
F_B       equ 1                 ; revision B or newer

hw_isr: mov  bp,32
.again: mov  dx,[io]
        add  dx,0Eh
        in   ax,dx
        and  ax,INTS
        jz   .done
        mov  bx,ax
        mov  ax,C_ACK+0401h
        call cmd
        test bl,4
        jz   .rx
        call txstatus
.rx:    test bl,2
        jz   .r
        inc  dword [st_ine]     ; bus error: do not loop on interrupts
        mov  ax,C_INTEN+(INTS & ~2)
        call cmd
.r:     call rxring
        dec  bp
        jnz  .again
.done:  mov  ax,C_ACK+0061h     ; latch, RxEarly, IntRequested
        jmp  cmd

rxring: mov  bx,[rxcur]         ; BX = descriptor, [rxptr] = buffer
        mov  eax,[bx+4]
        test ah,80h             ; UpComplete
        jz   .end
        mov  si,[rxptr]
        test ah,40h
        jnz  .bad
        mov  cx,ax
        and  cx,1FFFh
        cmp  cx,14
        jb   .bad
        cmp  cx,1514
        ja   .bad
        call deliver
        jmp  .next
.bad:   inc  dword [st_ine]
.next:  mov  bx,[rxcur]
        mov  dword [bx+4],0
        add  bx,16
        mov  ax,[rxptr]
        add  ax,1536
        cmp  bx,RXD+NRX*16
        jb   .s
        mov  bx,RXD
        mov  ax,RXBUF
.s:     mov  [rxcur],bx
        mov  [rxptr],ax
        mov  ax,C_UPGO          ; the card stops when the ring is full
        call cmd
        jmp  rxring
.end:   ret

; waits until the card has fetched the previous frame
hw_txwait:
        push cx
        mov  dx,[io]
        add  dx,24h
        xor  cx,cx
.w:     in   eax,dx
        or   eax,eax
        jz   .ok
        in   al,61h
        loop .w
        inc  dword [st_oute]    ; transmitter stuck
        pushf
        cli
        mov  ax,C_DNSTALL
        call cmdw
        mov  ax,C_TXRESET
        call cmdw
        xor  eax,eax
        mov  dx,[io]
        add  dx,24h
        out  dx,eax
        mov  ax,C_TXON
        call cmd
        mov  ax,C_DNGO
        call cmd
        popf
.ok:    pop  cx
        ret

; CX = length of the frame in TXBUF
hw_txgo:movzx eax,cx
        mov  ebx,eax
        test byte [isb],F_B
        jz   .f
        mov  ebx,10000000h      ; rev. B: no length rounding
.f:     mov  dword [TXD],0
        mov  [TXD+4],ebx
        or   eax,80000000h
        mov  [TXD+12],eax
        mov  ax,C_DNSTALL
        call cmdw
        mov  eax,[txdphys]
        mov  dx,[io]
        add  dx,24h
        out  dx,eax
        mov  ax,C_DNGO
        jmp  cmd

stopseq dw C_INTEN,C_INDEN,C_RXOFF,C_TXOFF,C_UPSTALL,C_DNSTALL,C_TXRESET,C_RXRESET+4,C_ACK+661h,-1

isb     db 0
align 4
txdphys dd 0
rxcur   dw RXD
rxptr   dw RXBUF
res_end:
        times -((res_end-$$+100h) > TXD) db 0   ; build error when the code runs into the buffers

%include "load.inc"
%include "pci.inc"
PHY0 equ 24
%include "mii.inc"
%include "el3init.inc"

hw_probe:
        mov  bx,[card]
        mov  al,[bx+4]
        mov  [isb],al
        mov  ax,4               ; global reset without a link reset
        call cmdw
        mov  cx,5
        call delay_ms
        jmp  getmac

hw_init:
        call setmac
        call media
        mov  ax,C_TXRESET
        call cmdw
        mov  ax,C_RXRESET+4
        call cmdw
        mov  ax,C_STATOFF
        call cmd
        mov  ax,C_TXTHR+7FFh    ; transmit only once the whole frame is there
        call cmd
        test byte [isb],F_B
        jnz  .b
        mov  dx,[io]
        add  dx,2Fh
        mov  al,1
        out  dx,al
.b:     call link
        ; descriptors
        xor  eax,eax
        mov  ax,cs
        shl  eax,4
        mov  ebx,eax            ; EBX = physical address of the segment
        add  eax,TXD
        mov  [txdphys],eax
        add  eax,TXBUF-TXD
        mov  [TXD+8],eax
        mov  di,RXD
        lea  eax,[ebx+RXD]
        lea  edx,[ebx+RXBUF]
        mov  cx,NRX
.d:     add  eax,16
        mov  [di],eax
        mov  dword [di+4],0
        mov  [di+8],edx
        mov  dword [di+12],80000000h+1536
        add  edx,1536
        add  di,16
        loop .d
        lea  eax,[ebx+RXD]
        mov  [RXD+(NRX-1)*16],eax
        mov  [rxdphys],eax
        clc
        ret

hw_start:
        mov  ax,C_UPSTALL
        call cmdw
        mov  eax,[rxdphys]
        mov  dx,[io]
        add  dx,38h
        out  dx,eax
        mov  ax,C_UPGO
        call cmd
        mov  ax,C_FILTER+5
        call cmd
        mov  ax,C_ACK+661h
        call cmd
        mov  ax,C_INDEN+INTS
        call cmd
        mov  ax,C_INTEN+INTS
        call cmd
        mov  ax,C_RXON
        call cmd
        mov  ax,C_TXON
        jmp  cmd

; connector selection -> [xcvr], written to InternalConfig and MediaStatus
media:  mov  al,3
        call win
        mov  dx,[io]
        in   eax,dx
        mov  [icfg],eax
        add  dx,8
        in   ax,dx
        mov  cx,ax              ; CX = available connectors
        mov  al,[opt_m]
        cmp  al,0FEh
        jb   .set               ; forced with /m
        mov  bx,.autob
        test byte [isb],F_B
        jnz  .t
        mov  bx,.auto
        and  cx,7Fh
.t:     mov  al,[bx+1]
        test cl,[bx]
        jnz  .set
        add  bx,2
        cmp  byte [bx],0
        jne  .t
        mov  eax,[icfg]         ; nothing fits: setting from EEPROM
        shr  eax,20
        and  al,0Fh
.set:   jmp  setxcvr
.auto   db 40h,6, 02h,4, 04h,5, 08h,0, 20h,1, 10h,3, 0    ; 3C900/3C905
.autob  db 02h,8, 04h,5, 08h,0, 20h,1, 10h,3, 40h,6, 0    ; rev. B and C

; link state and duplex from autonegotiation
link:   call prmedia
        mov  al,[xcvr]
        cmp  al,6
        je   miilink
        cmp  al,8
        je   miilink
        cmp  al,0
        jne  .r
        mov  al,4               ; 10BASE-T without a PHY: linkDetect bit
        call win
        mov  cx,100
        call delay_ms
        mov  dx,[io]
        add  dx,0Ah
        in   ax,dx
        test ah,8
        jz   miilink.down
.r:     ret
rxdphys dd 0
m_help  db 'Usage: C90XPKT [0x60] [/m:auto|tp|aui|bnc|mii|nway|fx] [/n:card|/d:PCIaddr] [/u]',13,10,'$'
align 2
pcitab: dw 10B7h,9000h,0,n9000, 10B7h,9001h,0,n9001, 10B7h,9050h,0,n9050, 10B7h,9051h,0,n9051
        dw 10B7h,9004h,1,n9004, 10B7h,9005h,1,n9005, 10B7h,9006h,1,n9006, 10B7h,900Ah,1,n900a
        dw 10B7h,9055h,1,n9055, 10B7h,9056h,1,n9056, 10B7h,9058h,1,n9058, 10B7h,905Ah,1,n905a
        dw 10B7h,9200h,1,n9200, 10B7h,9201h,1,n9201, 10B7h,9202h,1,n9202, 10B7h,9210h,1,n9210
        dw 10B7h,7646h,1,n7646, 10B7h,9800h,1,n9800, 10B7h,9805h,1,n9805, 0
n9000   db '3C900-TPO$'
n9001   db '3C900-COMBO$'
n9050   db '3C905-TX$'
n9051   db '3C905-T4$'
n9004   db '3C900B-TPO$'
n9005   db '3C900B-COMBO$'
n9006   db '3C900B-TPC$'
n900a   db '3C900B-FL$'
n9055   db '3C905B-TX$'
n9056   db '3C905B-T4$'
n9058   db '3C905B-COMBO$'
n905a   db '3C905B-FX$'
n9200   db '3C905C-TX$'
n9201   db '3C920$'
n9202   db '3C920B$'
n9210   db '3C920B-WNM$'
n7646   db '3CSOHO100-TX$'
n9800   db '3C980-TX$'
n9805   db '3C980C-TX$'
init_end:
