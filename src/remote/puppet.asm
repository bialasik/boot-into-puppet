; PUPPET.COM - remote control agent over UDP.
;
; Takes over INT 60h: receives IP and ARP frames from the real driver, keeps the packets for its own port
; and hands the rest to mTCP programs, which still see an ordinary packet driver. Protocol: remote/PROTOCOL.md
; Accepts commands from anyone on the internal network, that is from private IP addresses.
;
; PUPPET      loads the agent or refreshes its IP address (from the %MTCPCFG% file)
; PUPPET /u   removes the agent from memory
bits 16
cpu 386
org 100h
VER     equ 2
PORT    equ 19930
PORTBE  equ ((PORT & 0FFh) << 8) | (PORT >> 8)
H       equ 42                          ; start of the UDP data in a frame
SES     equ H+4                         ; header: 'PUP2', session, number, operation, status, data length
SEQ     equ H+8
OPC     equ H+12
STA     equ H+13
LEN     equ H+14
HDR     equ 16
DATA    equ H+HDR                       ; operation data
XHDR    equ 26                          ; header of the INTR operation
XMAX    equ 1100                        ; INTR data buffer
FMAX    equ DATA+XHDR+XMAX
RXMAX   equ 1514
; state of the DOS operation
D_NONE  equ 0
D_WAIT  equ 1                           ; waiting for a safe moment
D_RUN   equ 2
D_DONE  equ 3                           ; reply ready, not sent
D_SENT  equ 4                           ; sent, kept in case it is asked for again
; reply status
S_OK    equ 0
S_PEND  equ 1
S_BUSY  equ 2
S_BAD   equ 3
S_SESS  equ 4

        jmp  init

; ======================= INT 60h =======================
i60:    jmp  near i60go
        db   'PKT DRVR',0
        db   'PUPPET',VER
i60go:  cmp  ah,2
        je   .acc
        cmp  ah,3
        je   .rel
.pass:  inc  byte [cs:indrv]
        pushf
        call far [cs:old60]
        dec  byte [cs:indrv]            ; INC and DEC leave CF alone
        call svcm
.ret:   push bp
        mov  bp,sp
        jc   .c
        and  byte [bp+6],0FEh
        pop  bp
        iret
.c:     or   byte [bp+6],1
        pop  bp
        iret
.acc:   cmp  al,1                       ; access_type: we handle IP and ARP ourselves
        jne  .pass
        jcxz .all
        cmp  cx,2
        jb   .pass
        push bx
        xor  bx,bx
        cmp  word [si],0008h
        je   .a1
        mov  bl,4
        cmp  word [si],0608h
        je   .a1
        pop  bx
        jmp  .pass
.a1:    cmp  dword [cs:client+bx],0
        jne  .inuse
        mov  [cs:client+bx],di
        mov  [cs:client+bx+2],es
        shr  bx,1
        mov  ax,[cs:hnd+bx]
        pop  bx
        clc
        jmp  .ret
.all:   push bx                         ; type length 0 = all frames (mTCP does this): IP and ARP together
        xor  bx,bx
        cmp  dword [cs:client],0
        jne  .inuse
        cmp  dword [cs:client+4],0
        jne  .inuse
        mov  [cs:client+4],di
        mov  [cs:client+6],es
        mov  byte [cs:allcl],1
        jmp  .a1
.inuse: pop  bx
        mov  dh,10                      ; TYPE_INUSE
        stc
        jmp  .ret
.rel:   push bx
        cmp  bx,[cs:hnd]
        mov  bx,0
        je   .r1
        pop  bx
        push bx
        cmp  bx,[cs:hnd+2]
        mov  bx,4
        je   .r1
        pop  bx
        jmp  .pass
.r1:    cmp  dword [cs:client+bx],0
        je   .bad
        mov  dword [cs:client+bx],0
        cmp  byte [cs:allcl],0
        je   .r2
        mov  byte [cs:allcl],0
        mov  dword [cs:client],0
        mov  dword [cs:client+4],0
.r2:    pop  bx
        clc
        jmp  .ret
.bad:   pop  bx
        mov  dh,1                       ; BAD_HANDLE
        stc
        jmp  .ret

; ======================= receiving frames (called by the driver) =======================
rcv:    or   ax,ax
        jnz  .pkt
        cmp  byte [cs:inrcv],0
        jne  .drop
        cmp  cx,RXMAX
        ja   .drop
        mov  [cs:rxlen],cx
        push cs
        pop  es
        mov  di,rxbuf
        retf
.drop:  xor  di,di
        mov  es,di
        retf
.pkt:   pushf
        pushad
        push ds
        push es
        cld
        push cs
        pop  ds
        push cs
        pop  es
        inc  byte [inrcv]
        xor  si,si
        cmp  bx,[hnd]
        je   .h
        mov  si,4
.h:     mov  [rxcl],si
        mov  [rxh],bx
        call classify
        jc   .fin
        mov  si,[rxcl]
        cmp  dword [client+si],0
        je   .fin
        xor  ax,ax
        mov  bx,[rxh]
        mov  cx,[rxlen]
        mov  di,si
        mov  si,rxbuf
        call far [client+di]
        cld
        push cs
        pop  ds
        mov  ax,es
        or   ax,di
        jz   .fin
        push es
        push di
        mov  si,rxbuf
        mov  cx,[rxlen]
        shr  cx,1
        rep  movsw
        adc  cx,cx
        rep  movsb
        mov  di,[rxcl]
        mov  bx,[rxh]
        mov  cx,[rxlen]
        mov  ax,1
        pop  si
        pop  ds
        call far [cs:client+di]
.fin:   push cs
        pop  ds
        dec  byte [inrcv]
        pop  es
        pop  ds
        popad
        popf
        retf

; CF=1: frame for the agent (or dropped), CF=0: hand it to the program
classify:
        mov  ax,[rxbuf+12]
        cmp  ax,0608h
        je   .arp
        cmp  ax,0008h
        jne  .no
        cmp  word [rxlen],DATA
        jb   .no
        cmp  byte [rxbuf+14],45h
        jne  .no
        cmp  byte [rxbuf+23],17
        jne  .no
        test word [rxbuf+20],0FF3Fh     ; fragments
        jnz  .no
        cmp  word [rxbuf+36],PORTBE
        jne  .no
        cmp  dword [rxbuf+H],'PUP2'
        jne  .no
        test byte [rxbuf],1             ; broadcast is used to find the agent
        jnz  .me
        mov  eax,[myip]
        cmp  [rxbuf+30],eax
        jne  .no
.me:    mov  ax,[rxbuf+26]              ; sender: private addresses only
        cmp  al,10
        je   .lan
        cmp  ax,192 | 168 << 8
        je   .lan
        cmp  ax,169 | 254 << 8
        je   .lan
        and  ah,0F0h
        cmp  ax,172 | 16 << 8
        jne  .eat
.lan:   mov  ax,[rxbuf+LEN]
        cmp  ax,XHDR+XMAX
        ja   .eat
        mov  cx,[rxbuf+38]              ; the UDP length must match, because the checksum depends on it
        xchg cl,ch
        sub  cx,8+HDR
        cmp  cx,ax
        jne  .eat
        add  ax,DATA
        cmp  ax,[rxlen]
        ja   .eat
        cmp  byte [fstate],0
        jne  .eat                       ; busy: the other side will repeat
        mov  cx,ax
        mov  si,rxbuf
        mov  di,fbuf
        rep  movsb
        mov  byte [fstate],1
.eat:   stc
        ret
.arp:   cmp  word [rxbuf+20],0100h
        jne  .no
        mov  eax,[myip]
        cmp  [rxbuf+38],eax
        jne  .no
        cmp  byte [arppend],0
        jne  .no
        mov  di,arpbuf
        mov  si,rxbuf+22                ; to: the asker's MAC
        call .mac
        mov  si,mymac
        call .mac
        mov  si,rxbuf+12
        movsd
        movsd
        mov  ax,0200h                   ; reply
        stosw
        mov  si,mymac
        call .mac
        mov  eax,[myip]
        stosd
        mov  si,rxbuf+22
        call .mac
        movsd
        mov  byte [arppend],1
.no:    clc
        ret
.mac:   movsd
        movsw
        ret

; ======================= interrupts =======================
irqh:   inc  byte [cs:inisr]
        pushf
        call far [cs:oldirq]
        dec  byte [cs:inisr]
        jmp  short work
i08:    pushf
        call far [cs:old08]
work:   call svcm
        call dosm.idle
        call svcm
        iret
i28:    pushf
        call far [cs:old28]
        inc  dword [cs:cnt28]
        call svcm
        call dosm.int28
        call svcm
        iret
i13:    inc  byte [cs:in13]
        pushf
        call far [cs:old13]
        dec  byte [cs:in13]
        retf 2
i24:    mov  al,3
i23:    iret

; ======================= fast operations: any time outside the driver =======================
svcm:   pushf
        cli
        cmp  byte [cs:fstate],0
        jne  .w
        cmp  byte [cs:arppend],0
        jne  .w
        cmp  byte [cs:dstate],D_DONE
        jne  .x
.w:     cmp  word [cs:indrv],0          ; indrv and inisr
        jne  .x
        cmp  word [cs:insvc],0          ; insvc and inrcv
        jne  .x
        mov  byte [cs:insvc],1
        mov  [cs:svcsp],sp
        mov  [cs:svcsp+2],ss
        push cs
        pop  ss
        mov  sp,svcstk.top
        pushad
        push ds
        push es
        push fs
        push cs
        pop  ds
        push cs
        pop  es
        cld
        sti
        cmp  byte [arppend],0
        je   .f
        mov  si,arpbuf
        mov  cx,60
        call send
        mov  byte [arppend],0
.f:     mov  byte [left],8              ; more requests may arrive while we are sending
.f1:    cmp  byte [fstate],0
        je   .d
        mov  byte [fstate],2            ; 2 = being processed; reply frees the buffer before sending
        call fast
        cmp  byte [fstate],2
        jne  .f2
        mov  byte [fstate],0
.f2:    dec  byte [left]
        jnz  .f1
.d:     cmp  byte [dstate],D_DONE
        jne  .e
        mov  bx,dbuf
        call reply
        mov  byte [dstate],D_SENT
.e:     cli
        pop  fs
        pop  es
        pop  ds
        popad
        lss  sp,[cs:svcsp]
        mov  byte [cs:insvc],0
.x:     popf
        ret

; DS:SI = frame, CX = length
send:   cmp  cx,60
        jae  .n
        mov  cx,60
.n:     mov  bp,3
.r:     push cx
        push si
        push bp
        mov  ah,4
        inc  byte [indrv]
        pushf
        cli
        call far [old60]
        push cs
        pop  ds
        push cs
        pop  es
        dec  byte [indrv]
        cld
        pop  bp
        pop  si
        pop  cx
        jnc  .ok
        dec  bp
        jnz  .r
.ok:    ret

; BX = frame, CX = UDP length -> AX = sum with the pseudo header (FFFFh: good). Changes CX, SI
usum:   mov  si,cx
        mov  byte [bx+si+34],0          ; pad an odd length
        mov  ax,cx
        xchg al,ah
        add  ax,1100h                   ; protocol 17
        adc  ax,0
        inc  cx
        shr  cx,1
        lea  si,[bx+26]                 ; both IP addresses with UDP right behind them
        add  cx,4                       ; CF=0
.l:     adc  ax,[si]
        inc  si
        inc  si
        loop .l
        adc  ax,0
        ret

; BX = frame with status and data ready: addresses, checksums, send
reply:  or   byte [bx+OPC],80h
        mov  cx,[bx+LEN]
        mov  eax,[bx+6]                 ; Ethernet
        mov  [bx],eax
        mov  ax,[bx+10]
        mov  [bx+4],ax
        mov  eax,[mymac]
        mov  [bx+6],eax
        mov  ax,[mymac+4]
        mov  [bx+10],ax
        mov  eax,[bx+26]                ; IP
        mov  [bx+30],eax
        mov  eax,[myip]
        mov  [bx+26],eax
        mov  ax,cx
        add  ax,20+8+HDR
        xchg al,ah
        mov  [bx+16],ax
        inc  word [ipid]
        mov  ax,[ipid]
        mov  [bx+18],ax
        mov  word [bx+20],0
        mov  word [bx+22],1140h         ; TTL 64, UDP
        mov  word [bx+24],0
        push cx
        xor  ax,ax
        mov  cx,10
        lea  si,[bx+14]
        clc
.s:     adc  ax,[si]
        inc  si
        inc  si
        loop .s
        adc  ax,0
        not  ax
        mov  [bx+24],ax
        pop  cx
        mov  ax,[bx+34]                 ; UDP
        mov  [bx+36],ax
        mov  word [bx+34],PORTBE
        mov  ax,cx
        add  ax,8+HDR
        xchg al,ah
        mov  [bx+38],ax
        mov  word [bx+40],0
        push cx
        add  cx,8+HDR
        call usum
        pop  cx
        not  ax
        or   ax,ax
        jnz  .u1
        dec  ax                         ; 0 would mean no checksum
.u1:    mov  [bx+40],ax
        add  cx,DATA
        mov  si,bx
        cmp  bx,fbuf
        jne  send
        mov  di,txbuf
        push cx
        rep  movsb
        pop  cx
        mov  si,txbuf
        mov  byte [fstate],0
        jmp  send

; frame in fbuf: verify the checksum and execute
fast:   mov  bx,fbuf
        cmp  word [bx+40],0             ; the sender did not compute a checksum
        je   .sum
        mov  cx,[bx+LEN]
        add  cx,8+HDR
        call usum
        inc  ax
        jnz  .ret
.sum:   movzx di,byte [bx+OPC]
        mov  byte [bx+STA],S_OK
        or   di,di
        jz   hello
        cmp  di,NOPS
        jae  .ret                       ; also our own replies bounced back
        mov  eax,[session]
        cmp  eax,[bx+SES]
        je   .s1
.sess:  mov  eax,[session]              ; old session (e.g. after a restart) or somebody else has taken over
        mov  [bx+SES],eax
        mov  al,S_SESS
        jmp  status
.s1:    mov  eax,[bx+SEQ]
        cmp  di,OP_INTR
        je   .intr
        cmp  eax,[lastseq]
        ja   .new
        mov  si,peer
        call from
        jne  .sess
        cmp  eax,[lastseq]
        jb   .ret
        test byte [opflag+di],1         ; repeated request that must not be executed twice
        jz   .new
        mov  eax,[lres]
        mov  [bx+DATA],eax
        mov  cx,4
        jmp  datalen
.new:   mov  [lastseq],eax
        mov  si,peer
        call setfrom
        shl  di,1
        lea  si,[bx+DATA]
        mov  cx,[bx+LEN]
        jmp  [optab+di]
.ret:   ret
.intr:  cmp  byte [dstate],D_NONE
        je   .i1
        cmp  eax,[dbuf+SEQ]
        jne  .i1
        mov  si,dpeer
        call from
        jne  .i1
        mov  al,S_PEND
        cmp  byte [dstate],D_SENT
        jne  status
        mov  byte [dstate],D_DONE       ; lost reply: send it again
        call undo
        ret
.i1:    cmp  eax,[lastseq]
        ja   .i3
        mov  si,peer
        call from
        je   .ret
        jmp  .sess
.i3:    mov  al,S_BUSY
        cmp  byte [dstate],D_NONE
        je   .i2
        cmp  byte [dstate],D_SENT
        jne  status
.i2:    mov  al,S_BAD
        cmp  word [bx+LEN],XHDR
        jb   status
        mov  eax,[bx+SEQ]
        mov  [lastseq],eax
        mov  si,peer
        call setfrom
        mov  si,dpeer
        call setfrom
        mov  cx,[bx+LEN]
        add  cx,DATA
        mov  si,bx
        mov  di,dbuf
        rep  movsb
        mov  byte [dstate],D_WAIT
        ret
; SI = remembered sender (address, port); ZF=1: frame BX is from them. Every controller numbers its own operations
from:   push eax
        mov  eax,[bx+26]
        cmp  eax,[si]
        jne  .r
        mov  ax,[bx+34]
        cmp  ax,[si+4]
.r:     pop  eax
        ret
setfrom: push eax
        mov  eax,[bx+26]
        mov  [si],eax
        mov  ax,[bx+34]
        mov  [si+4],ax
        pop  eax
        ret
; before sending dbuf again restore the sender's addresses (reply swaps them)
undo:   mov  eax,[fbuf+6]
        mov  [dbuf+6],eax
        mov  ax,[fbuf+10]
        mov  [dbuf+10],ax
        mov  eax,[fbuf+26]
        mov  [dbuf+26],eax
        mov  ax,[fbuf+34]
        mov  [dbuf+34],ax
        ret

status: mov  [bx+STA],al               ; reply with just the status AL
        xor  cx,cx
datalen: mov [bx+LEN],cx               ; reply with CX bytes of data in fbuf
        jmp  reply

OP_INTR equ 10
NOPS    equ 11
optab   dw hello,o_peek,o_poke,o_port,o_keys,o_scan,o_stat,o_index,o_boot,o_cancel
opflag  db 0,0,1,1,1,1,0,0,0,0,0

hello:  mov  cx,[bx+LEN]
        cmp  cx,8                       ; the asker's random number goes back in the reply
        jne  .r
        lea  di,[bx+DATA+8]
        mov  eax,[session]
        mov  [bx+SES],eax
        mov  si,info
        mov  cx,info.len
        rep  movsb
        mov  cx,info.len+8
        jmp  datalen
.r:     ret

; PEEK: seg, offset, length, step(1/2), VGA plane (FFh = plain read)
o_peek: cmp  cx,8
        jne  bad
        lodsw
        call segfix
        mov  fs,ax
        lodsw
        xchg ax,bp
        lodsw
        xchg ax,cx
        lodsw
        xchg ax,dx                      ; DL = step, DH = plane
        cmp  cx,XMAX
        ja   bad
        lea  di,[bx+DATA]
        push cx
        cmp  dh,3
        ja   .plain
        cli
        push dx
        mov  al,dh
        mov  dx,3CEh
        push ax
        in   al,dx                      ; the program's index
        mov  [gci],al
        mov  al,4
        out  dx,al
        inc  dx
        in   al,dx
        mov  [gc4],al
        pop  ax
        out  dx,al
        dec  dx
        mov  al,5
        out  dx,al
        inc  dx
        in   al,dx
        mov  [gc5],al
        and  al,0F7h
        out  dx,al
        pop  dx
        call .copy
        mov  dx,3CEh
        mov  al,5
        mov  ah,[gc5]
        out  dx,ax
        mov  al,4
        mov  ah,[gc4]
        out  dx,ax
        mov  al,[gci]
        out  dx,al
        sti
        jmp  short .ok
.plain: call .copy
.ok:    pop  cx
        jmp  datalen
.copy:  xor  dh,dh
        xchg bp,si
        jcxz .e
.l:     mov  al,[fs:si]
        stosb
        add  si,dx
        loop .l
.e:     ret
bad:    mov  al,S_BAD
        jmp  status
; AX = FFFFh means the agent's segment
segfix: cmp  ax,-1
        jne  .r
        mov  ax,cs
.r:     ret

; POKE: seg, offset, data
o_poke: sub  cx,4
        jb   bad
        lodsw
        call segfix
        push es
        mov  es,ax
        lodsw
        xchg ax,di
        rep  movsb
        pop  es
res0:   xor  eax,eax
res:    mov  [lres],eax                 ; 4 byte result, remembered in case of a repeat
        mov  [bx+DATA],eax
        mov  cx,4
        jmp  datalen

; PORT: size 1/2/4 (+80h = write), port, value
o_port: cmp  cx,7
        jne  bad
        lodsb
        mov  cl,al
        lodsw
        xchg ax,dx
        lodsd
        cmp  cl,81h
        je   .o1
        cmp  cl,82h
        je   .o2
        cmp  cl,84h
        je   .o4
        xor  eax,eax
        cmp  cl,1
        je   .i1
        cmp  cl,2
        je   .i2
        cmp  cl,4
        jne  bad
        in   eax,dx
        jmp  res
.i1:    in   al,dx
        jmp  res
.i2:    in   ax,dx
        jmp  res
.o1:    out  dx,al
        jmp  res0
.o2:    out  dx,ax
        jmp  res0
.o4:    out  dx,eax
        jmp  res0

; KEYS: words (key code * 256 + character) into the BIOS buffer; result = how many fitted
o_keys: shr  cx,1
        xor  bp,bp
        push es
        mov  ax,40h
        mov  es,ax
        jcxz .e
.l:     cli
        mov  di,[es:1Ch]
        mov  dx,di
        inc  dx
        inc  dx
        cmp  dx,[es:82h]
        jb   .w
        mov  dx,[es:80h]
.w:     cmp  dx,[es:1Ah]
        je   .e                         ; full
        lodsw
        mov  [es:di],ax
        mov  [es:1Ch],dx
        sti
        inc  bp
        loop .l
.e:     sti
        pop  es
        movzx eax,bp
        jmp  res

; SCAN: raw codes through the keyboard controller (command D2h), for programs with their own INT 9 handler
o_scan: xor  bp,bp
        jcxz .e
.l:     mov  ah,3                       ; wait until the previous code has been taken
        call kbwait
        jc   .e
        cli
        mov  al,0D2h
        out  64h,al
        mov  ah,2
        call kbwait
        lodsb
        out  60h,al
        sti
        inc  bp
        loop .l
        mov  ah,3
        call kbwait
.e:     movzx eax,bp
        jmp  res
kbwait: push cx                         ; until (port 64h & AH) = 0, at most about 50 ms
        mov  cx,50000
.w:     in   al,64h
        test al,ah
        jz   .ok
        out  0EDh,al
        loop .w
        pop  cx
        stc
        ret
.ok:    pop  cx
        clc
        ret

; STAT: is the computer waiting for a command, what is running
o_stat: lea  di,[bx+DATA]
        mov  eax,[cnt28]
        stosd
        push es
        mov  ax,40h
        mov  es,ax
        mov  eax,[es:6Ch]
        pop  es
        stosd
        push es
        les  si,[indos]
        mov  dl,[es:si]                 ; InDOS
        mov  dh,[es:si-1]               ; critical error
        pop  es
        mov  ax,dx
        stosw
        mov  al,[in13]
        mov  ah,[dstate]
        stosw
        push bx
        push di
        mov  ah,51h                     ; does not use the DOS stacks, always allowed
        int  21h
        pop  di
        xchg ax,bx
        pop  bx
        push cs
        pop  ds
        push cs
        pop  es
        stosw
        mov  eax,[dbuf+SEQ]
        stosd
        mov  cx,18
        jmp  datalen

; INDEX: index port, first, count - VGA registers (CRTC, sequencer, GC), restoring the index
o_index: cmp cx,4
        jne  bad
        lodsw
        xchg ax,dx
        lodsw                           ; AL = first, AH = count
        movzx cx,ah
        lea  di,[bx+DATA]
        push cx
        jcxz .e
        xchg al,ah
        cli
        in   al,dx
        push ax
        xchg al,ah
.l:     push ax
        out  dx,al
        inc  dx
        in   al,dx
        dec  dx
        stosb
        pop  ax
        inc  ax
        loop .l
        pop  ax
        out  dx,al
        sti
.e:     pop  cx
        jmp  datalen

; BOOT: 0 = quick restart, 1 = with the memory test
o_boot: push word [si]
        xor  cx,cx
        call datalen
        mov  cx,3000                    ; a moment to send the reply
.w:     mov  dx,50
.w1:    in   al,61h
        dec  dx
        jnz  .w1
        loop .w
        pop  ax
        cli
        mov  dx,40h
        mov  ds,dx
        mov  word [72h],1234h
        or   al,al
        jz   .go
        mov  word [72h],0
.go:    xor  cx,cx
.k:     in   al,64h
        test al,2
        loopnz .k
        mov  al,0FEh
        out  64h,al
        xor  cx,cx
.p:     in   al,61h
        loop .p
        jmp  0FFFFh:0

o_cancel:
        xor  ax,ax
        cli
        cmp  byte [dstate],D_WAIT
        jne  .n
        mov  byte [dstate],D_NONE
        inc  ax
.n:     sti
        mov  [bx+DATA],ax
        mov  cx,2
        jmp  datalen

; ======================= operations through DOS and BIOS: only at a safe moment =======================
dosm:
.int28: pushf
        cli
        push ax
        mov  al,1
        jmp  short .c
.idle:  pushf
        cli
        push ax
        xor  al,al
.c:     cmp  byte [cs:dstate],D_WAIT
        jne  .x
        cmp  word [cs:indrv],0
        jne  .x
        cmp  word [cs:insvc],0
        jne  .x
        cmp  word [cs:in13],0           ; in13 and dosrun
        jne  .x
        push es
        push bx
        les  bx,[cs:indos]
        cmp  [es:bx],al
        ja   .no
        cmp  byte [es:bx-1],0
        jne  .no
        or   al,al
        jnz  .yes
        mov  al,0Bh                     ; is another hardware interrupt being serviced?
        out  20h,al
        out  0A0h,al
        jmp  short $+2
        in   al,0A0h
        mov  ah,al
        in   al,20h
        or   ah,al
        mov  al,0Ah
        out  20h,al
        out  0A0h,al
        or   ah,ah
        jnz  .no
.yes:   pop  bx
        pop  es
        mov  byte [cs:dstate],D_RUN
        mov  byte [cs:dosrun],1
        mov  [cs:dossp],sp
        mov  [cs:dossp+2],ss
        push cs
        pop  ss
        mov  sp,dosstk.top
        pushad
        push ds
        push es
        push fs
        push gs
        push cs
        pop  ds
        cld
        xor  ax,ax
        mov  es,ax
        push dword [es:1Bh*4]
        push dword [es:23h*4]
        push dword [es:24h*4]
        mov  ax,cs
        shl  eax,16
        mov  ax,i23
        mov  [es:1Bh*4],eax
        mov  [es:23h*4],eax
        mov  ax,i24
        mov  [es:24h*4],eax
        sti
        mov  ah,51h
        int  21h
        push bx
        mov  ah,2Fh
        int  21h
        push es
        push bx
        mov  bx,cs
        mov  ah,50h
        int  21h
        mov  dx,dta
        mov  ah,1Ah
        int  21h
        call intr
        pop  dx
        pop  ds
        mov  ah,1Ah
        int  21h
        pop  bx
        mov  ah,50h
        int  21h
        cli
        xor  ax,ax
        mov  es,ax
        pop  dword [es:24h*4]
        pop  dword [es:23h*4]
        pop  dword [es:1Bh*4]
        pop  gs
        pop  fs
        pop  es
        pop  ds
        popad
        lss  sp,[cs:dossp]
        mov  byte [cs:dstate],D_DONE
        mov  byte [cs:dosrun],0
.x:     pop  ax
        popf
        ret
.no:    pop  bx
        pop  es
        jmp  .x

; INTR: number, 0, result seg:off, result byte count, registers AX BX CX DX SI DI BP DS ES, data
X       equ dbuf+DATA
intr:   mov  al,[X]
        mov  [.n],al
        mov  ah,[X+9]                   ; AH of the request
        cmp  al,20h
        je   .bad
        cmp  al,27h
        je   .bad
        cmp  al,21h
        jne  .ok
        cmp  ah,0Ch                     ; console functions and ones that end the program would break DOS
        jbe  .bad
        cmp  ah,31h
        je   .bad
        cmp  ah,4Bh
        je   .bad
        cmp  ah,4Ch
        je   .bad
.ok:    mov  ax,[X+2]
        call segfix
        mov  [outp+2],ax
        mov  ax,[X+4]
        mov  [outp],ax
        mov  ax,[X+6]
        cmp  ax,XMAX
        ja   .bad
        mov  [outl],ax
        mov  ax,[X+22]
        call segfix
        mov  [X+22],ax
        mov  ax,[X+24]
        call segfix
        mov  es,ax
        mov  ax,[X+8]
        mov  bx,[X+10]
        mov  cx,[X+12]
        mov  dx,[X+14]
        mov  si,[X+16]
        mov  di,[X+18]
        mov  bp,[X+20]
        mov  ds,[X+22]
        jmp  short $+2
        db   0CDh
.n      db   0
        pushf
        pop  word [cs:X]
        mov  [cs:X+2],ax
        mov  [cs:X+4],bx
        mov  [cs:X+6],cx
        mov  [cs:X+8],dx
        mov  [cs:X+10],si
        mov  [cs:X+12],di
        mov  [cs:X+14],bp
        mov  [cs:X+16],ds
        mov  [cs:X+18],es
        cld
        push cs
        pop  es
        mov  di,X+XHDR
        mov  cx,[cs:outl]
        push cx
        lds  si,[cs:outp]
        rep  movsb
        pop  cx
        push cs
        pop  ds
        add  cx,XHDR
        mov  [dbuf+LEN],cx
        mov  byte [dbuf+STA],S_OK
        ret
.bad:   mov  byte [dbuf+STA],S_BAD
        mov  word [dbuf+LEN],0
        ret

; ======================= resident data =======================
align 4
old60   dd 0
oldirq  dd 0
old08   dd 0
old28   dd 0
old13   dd 0
client  dd 0,0                          ; IP and ARP receivers registered by programs
hnd     dw 0,0
indrv   db 0                            ; pairs of bytes tested together as a word
inisr   db 0
insvc   db 0
inrcv   db 0
in13    db 0
dosrun  db 0
fstate  db 0
arppend db 0
allcl   db 0
dstate  db D_NONE
left    db 0
gci     db 0
gc4     db 0
gc5     db 0
rxlen   dw 0
rxcl    dw 0
rxh     dw 0
ipid    dw 0
outl    dw 0
outp    dd 0
svcsp   dd 0
dossp   dd 0
lres    dd 0
cnt28   dd 0
peer    times 6 db 0                    ; who executed the last operation
dpeer   times 6 db 0                    ; who ordered the current INTR operation
info:                                   ; contents of the HELLO reply
session dd 0
lastseq dd 0
        db   VER
nicirq  db 0FFh
mymac   times 6 db 0
myip    dd 0
myseg   dw 0
        dw   X+XHDR                     ; address of the INTR data buffer
        dw   dta
        dw   XMAX
indos   dd 0
tmpdir  times 64 db 0
.end:
info.len equ $-info
; --- buffers; stored in the file as zeros so that the loading code lies behind them and is not overwritten by a received frame ---
align 4, db 0
dta     times 128 db 0
rxbuf   times RXMAX db 0
align 4, db 0
fbuf    times FMAX+2 db 0
align 4, db 0
dbuf    times FMAX+2 db 0
txbuf   times FMAX+2 db 0
arpbuf  times 60 db 0
align 4, db 0
svcstk  times 640 db 0
.top:
dosstk  times 1280 db 0
.top:
resend:
%include "pinit.inc"
