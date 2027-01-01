; core.inc - shared core of the Puppet packet drivers (resident part)
; The card supplies (resident): hw_irqcheck, hw_isr, hw_txwait, hw_txgo, hw_setmode, hw_stop
; and the constants DRVNAME, DRVTYPE, TXBUF. Convention: DS=ES=CS, DF=0.
bits 16
cpu 386
MAXH      equ 8
H_LEN     equ 1                 ; handle structure (16 B): used, typelen, recv(4), type(10)
H_RECV    equ 2
H_TYPE    equ 6
; stack frame after pushad/push ds/push es
F_ES      equ 0
F_DS      equ 2
F_DI      equ 4
F_SI      equ 8
F_BX      equ 20
F_DX      equ 24
F_CX      equ 28
F_AX      equ 32
F_FL      equ 40
E_HANDLE  equ 1
E_CLASS   equ 2
E_TYPE    equ 3
E_NUMBER  equ 4
E_BADTYPE equ 5
E_TERM    equ 7
E_MODE    equ 8
E_SPACE   equ 9
E_INUSE   equ 10
E_CMD     equ 11
E_SEND    equ 12

section .text
org 100h
        jmp  boot
pkt_entry:
        jmp  short pkt_go
        nop
        db   'PKT DRVR',0
pkt_go: pushad
        push ds
        push es
        mov  bp,sp
        cld
        and  byte [bp+F_FL],0FEh
        push cs
        pop  ds
        mov  bl,ah
        xor  bh,bh
        mov  dh,E_CMD
        cmp  bl,25
        ja   .err
        add  bx,bx
        call [bx+ftab]
        jnc  .ok
.err:   mov  [bp+F_DX+1],dh
        or   byte [bp+F_FL],1
.ok:    pop  es
        pop  ds
        popad
        iret
ftab:   dw f_bad,f_info,f_access,f_release,f_send,f_term,f_addr,f_reset
        times 12 dw f_bad
        dw f_setmode,f_getmode,f_bad,f_bad,f_stats,f_bad

f_bad:  mov  dh,E_CMD
        stc
        ret
f_reset:clc
        ret
f_info: mov  word [bp+F_BX],1
        mov  word [bp+F_CX],0100h       ; class 1 (Ethernet), number 0
        mov  word [bp+F_DX],DRVTYPE
        mov  word [bp+F_SI],drvname
        mov  [bp+F_DS],cs
        mov  byte [bp+F_AX],2           ; basic + extended
        clc
        ret

; BX from the frame -> DI = handle structure
gethandle:
        mov  bx,[bp+F_BX]
        cmp  bx,MAXH
        jae  .bad
        mov  di,bx
        shl  di,4
        add  di,handles
        cmp  byte [di],0
        je   .bad
        clc
        ret
.bad:   mov  dh,E_HANDLE
        stc
        ret

f_access:
        mov  dh,E_CLASS
        cmp  byte [bp+F_AX],1
        jne  .err
        mov  dh,E_NUMBER
        cmp  byte [bp+F_DX],0
        jne  .err
        mov  dh,E_TYPE
        mov  ax,[bp+F_BX]
        cmp  ax,-1
        je   .t
        cmp  ax,DRVTYPE
        jne  .err
.t:     mov  dh,E_BADTYPE
        mov  dx,[bp+F_CX]
        mov  cx,dx                      ; CX = type length
        mov  dh,E_BADTYPE
        cmp  cx,8
        ja   .err
        mov  es,[bp+F_DS]               ; ES:SI = caller's type
        mov  si,[bp+F_SI]
        pushf
        cli
        xor  bx,bx                      ; free handle
        mov  di,handles
        mov  ax,MAXH
.scan:  cmp  byte [di],0
        jne  .used
        mov  bx,di
        jmp  .nx
.used:  push cx                         ; conflict when the common prefix is equal
        push si
        push di
        cmp  cl,[di+H_LEN]
        jbe  .min
        mov  cl,[di+H_LEN]
.min:   add  di,H_TYPE
        jcxz .same
.cmp:   mov  dl,[es:si]
        cmp  dl,[di]
        jne  .diff
        inc  si
        inc  di
        loop .cmp
.same:  pop  di
        pop  si
        pop  cx
        popf
        mov  dh,E_INUSE
        jmp  .err
.diff:  pop  di
        pop  si
        pop  cx
.nx:    add  di,16
        dec  ax
        jnz  .scan
        mov  dh,E_SPACE
        or   bx,bx
        jz   .full
        mov  [bx+H_LEN],cl
        mov  eax,[bp+F_DI]
        mov  [bx+H_RECV],ax
        mov  ax,[bp+F_ES]
        mov  [bx+H_RECV+2],ax
        lea  di,[bx+H_TYPE]
        jcxz .set
.cp:    mov  al,[es:si]
        mov  [di],al
        inc  si
        inc  di
        loop .cp
.set:   mov  byte [bx],1
        sub  bx,handles
        shr  bx,4
        mov  [bp+F_AX],bx
        popf
        clc
        ret
.full:  popf
.err:   stc
        ret

f_release:
        call gethandle
        jc   .r
        mov  byte [di],0
        clc
.r:     ret

f_send: mov  cx,[bp+F_CX]
        cmp  cx,1514
        ja   .bad
        cmp  cx,14
        jb   .bad
        cli
        cmp  byte [txbusy],0
        jne  .bad
        inc  byte [txbusy]
        test byte [bp+F_FL+1],2         ; interrupts as the caller had them
        jz   .ni
        sti
.ni:    call hw_txwait                  ; transmit buffer free?
        push cs
        pop  es
        mov  cx,[bp+F_CX]
        mov  si,[bp+F_SI]
        mov  ds,[bp+F_DS]
        mov  di,TXBUF
        push cx
        add  cx,3
        shr  cx,2
        rep  movsd
        pop  cx
        push cs
        pop  ds
        cmp  cx,60
        jae  .len
        mov  di,TXBUF                   ; pad with zeros to 60 B
        add  di,cx
        neg  cx
        add  cx,60
        xor  al,al
        rep  stosb
        mov  cx,60
.len:   movzx eax,cx
        cli
        inc  dword [st_outp]
        add  [st_outb],eax
        call hw_txgo
        dec  byte [txbusy]
        clc
        ret
.bad:   inc  dword [st_oute]
        mov  dh,E_SEND
        stc
        ret

f_addr: mov  dh,E_SPACE
        cmp  word [bp+F_CX],6
        jb   .err
        mov  es,[bp+F_ES]
        mov  di,[bp+F_DI]
        mov  si,mac
        mov  cx,3
        rep  movsw
        mov  word [bp+F_CX],6
        clc
        ret
.err:   stc
        ret

f_setmode:
        call gethandle
        jc   .r
        mov  cx,[bp+F_CX]
        mov  dh,E_MODE
        cmp  cx,1
        jb   .r
        cmp  cx,7
        cmc
        jc   .r
        pushf
        cli
        mov  [rxmode],cx
        call hw_setmode
        popf
        clc
.r:     ret
f_getmode:
        mov  ax,[rxmode]
        mov  [bp+F_AX],ax
        clc
        ret
f_stats:mov  word [bp+F_SI],stats
        mov  [bp+F_DS],cs
        clc
        ret

f_term: call gethandle
        jc   .r
        push di
        mov  di,handles                 ; only when nobody else is using it
        mov  cx,MAXH
        xor  ax,ax
.cnt:   add  al,[di]
        add  di,16
        loop .cnt
        pop  di
        mov  dh,E_TERM
        cmp  al,1
        jne  .err
        xor  bx,bx
        mov  es,bx
        mov  ax,cs
        mov  bl,[intno]
        shl  bx,2
        cmp  [es:bx+2],ax               ; are the vectors still ours?
        jne  .err
        mov  si,bx
        mov  bx,[irqvec]
        cmp  [es:bx+2],ax
        jne  .err
        cli
        mov  byte [di],0
        push si
        push bx
        call hw_stop
        pop  bx
        pop  si
        mov  eax,[oldirq]
        mov  [es:bx],eax
        mov  eax,[oldint]
        mov  [es:si],eax
        cmp  byte [wasmask],0
        je   .nomask
        call maskirq
.nomask:sti
        mov  ah,49h
        push cs
        pop  es
        int  21h
        push cs
        pop  ds
        clc
.r:     ret
.err:   stc
        ret
maskirq:mov  cl,[irq]
        mov  dx,21h
        cmp  cl,8
        jb   .m
        mov  dl,0A1h
        sub  cl,8
.m:     mov  ah,1
        shl  ah,cl
        in   al,dx
        or   al,ah
        out  dx,al
        ret

; --- card interrupt ---------------------------------------------------------
irq_entry:
        pushad
        push ds
        push es
        cld
        mov  ax,cs
        mov  ds,ax
        mov  es,ax
        cmp  byte [inisr],0
        jne  .other
        call hw_irqcheck                ; CF=1: not our card (shared line)
        jc   .other
        inc  byte [inisr]
        mov  [savsp],sp
        mov  [savsp+2],ss
        mov  ax,cs
        mov  ss,ax
        mov  sp,isrstk_top
        call hw_isr
        cli
        lss  sp,[savsp]
        dec  byte [inisr]
.eoi:   mov  al,20h
        cmp  byte [irq],8
        jb   .m
        out  0A0h,al
.m:     out  20h,al
        pop  es
        pop  ds
        popad
        iret
.other: cmp  byte [chain],0
        je   .eoi
        pop  es
        pop  ds
        popad
        jmp  far [cs:oldirq]

; Hands a frame to the receiver. SI=buffer in our segment, CX=length. Destroys registers except BX,BP,DS,ES.
deliver:
        push bx
        push bp
        movzx eax,cx
        inc  dword [st_inp]
        add  [st_inb],eax
        mov  di,handles
        xor  bx,bx
.l:     cmp  byte [di],0
        je   .n
        push cx
        push si
        push di
        movzx cx,byte [di+H_LEN]
        add  si,12
        add  di,H_TYPE
        cmp  cx,cx                      ; ZF=1 also for length 0
        repe cmpsb
        pop  di
        pop  si
        pop  cx
        je   .hit
.n:     add  di,16
        inc  bx
        cmp  bl,MAXH
        jb   .l
.drop:  inc  dword [st_lost]
        jmp  .out
.hit:   mov  eax,[di+H_RECV]
        mov  [upcall],eax
        push si
        push cx
        push bx
        xor  ax,ax                      ; 1st call: ask for a buffer
        call far [cs:upcall]
        cld
        pop  bx
        pop  cx
        push cs
        pop  ds
        pop  si
        mov  ax,es
        or   ax,di
        jz   .drop
        push di
        push cx
        mov  ax,cx
        shr  cx,2
        rep  movsd
        mov  cl,al
        and  cx,3
        rep  movsb
        pop  cx
        pop  si
        push es
        pop  ds
        mov  ax,1                       ; 2nd call: frame copied
        call far [cs:upcall]
        cld
.out:   mov  ax,cs
        mov  ds,ax
        mov  es,ax
        pop  bp
        pop  bx
        ret

drvname db DRVNAME,0
intno   db 60h
irq     db 0
chain   db 0
wasmask db 0
txbusy  db 0
inisr   db 0
mac     times 6 db 0
rxmode  dw 3
align 4
oldint  dd 0
oldirq  dd 0
savsp   dd 0
upcall  dd 0
io      dw 0
irqvec  dw 0
stats:
st_inp  dd 0
st_outp dd 0
st_inb  dd 0
st_outb dd 0
st_ine  dd 0
st_oute dd 0
st_lost dd 0
handles times MAXH*16 db 0
        times 512 db 0
isrstk_top:
