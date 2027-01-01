; Loading, refreshing the address and removing the agent
init:   cld
        mov  si,81h
.arg:   lodsb
        cmp  al,' '
        je   .arg
        cmp  al,'/'
        jne  .noarg
        lodsb
        or   al,20h
        cmp  al,'u'
        jne  usage
        mov  byte [unl],1
        jmp  short .arg2
.noarg: cmp  al,13
        jne  usage
.arg2:  mov  ax,3560h
        int  21h
        mov  [old60],bx
        mov  [old60+2],es
        lea  di,[bx+3]
        mov  si,m_sig
        mov  cx,9
        repe cmpsb
        jne  nodrv
        mov  cx,6                       ; ours comes right after the driver's signature
        repe cmpsb
        je   present
        cmp  byte [unl],0
        jne  notin
; --- first load ---
        call getip
        jc   noip
        mov  [myip],eax
        mov  di,m_tmp
        call getenv
        jc   .notmp
        mov  di,tmpdir
        mov  cx,63
.ct:    mov  al,[es:si]
        inc  si
        mov  [di],al
        inc  di
        or   al,al
        loopnz .ct
.notmp: mov  ah,34h
        int  21h
        mov  [indos],bx
        mov  [indos+2],es
        mov  [myseg],cs
        call rnd
        mov  si,t_ip
        call access
        jc   noacc
        mov  [hnd],ax
        mov  si,t_arp
        call access
        jnc  .a2
        mov  bx,[hnd]
        mov  ah,3
        int  60h
        jmp  noacc
.a2:    mov  [hnd+2],ax
        mov  bx,[hnd]
        push cs
        pop  es
        mov  di,mymac
        mov  cx,6
        mov  ah,6
        int  60h
        push cs
        pop  ds
        call findirq
        xor  ax,ax
        mov  es,ax
        cli
        mov  si,hooks
.h:     lodsw
        cmp  ax,-1
        je   .hd
        mov  di,ax                      ; DI = vector address
        lodsw
        mov  bx,ax                      ; BX = where to save the old one
        lodsw                           ; AX = new routine
        or   di,di
        jz   .h
        mov  ecx,[es:di]
        mov  [bx],ecx
        mov  [es:di],ax
        mov  [es:di+2],cs
        jmp  .h
.hd:    sti
        mov  dx,m_ok
        call puts
        mov  eax,[myip]
        call putip
        mov  dx,m_port
        call puts
        cmp  byte [nicirq],-1
        jne  .e1
        mov  dx,m_noirq
        call puts
.e1:    mov  es,[2Ch]
        mov  word [2Ch],0
        mov  ah,49h
        int  21h
        mov  dx,resend+15
        shr  dx,4
        mov  ax,3100h
        int  21h

; --- the agent is already running, ES = its segment ---
present: cmp byte [unl],0
        jne  unload
        push es
        call getip
        pop  es
        jc   noip
        mov  [es:myip],eax
        push eax
        mov  dx,m_upd
        call puts
        pop  eax
        call putip
        mov  dx,m_crlf
        jmp  exit0
unload: xor  ax,ax
        mov  fs,ax
        mov  bx,es
        mov  si,hooks                   ; has anybody hooked in after us?
        mov  al,[es:nicirq]
        cmp  al,-1
        je   .c
        call irqvec
        mov  [hooks.irq],di
.c:     lodsw
        cmp  ax,-1
        je   .ok
        mov  di,ax
        lodsw
        lodsw
        or   di,di
        jz   .c
        cmp  [fs:di],ax
        jne  busy
        cmp  [fs:di+2],bx
        jne  busy
        jmp  .c
.ok:    mov  si,hooks
        cli
.r:     lodsw
        cmp  ax,-1
        je   .rd
        mov  di,ax
        lodsw
        mov  bx,ax
        lodsw
        or   di,di
        jz   .r
        mov  eax,[es:bx]
        mov  [fs:di],eax
        jmp  .r
.rd:    sti
        mov  bx,[es:hnd]
        mov  ah,3
        push es
        int  60h
        pop  es
        mov  bx,[es:hnd+2]
        mov  ah,3
        push es
        int  60h
        pop  es
        push cs
        pop  ds
        mov  ah,49h
        int  21h
        mov  dx,m_gone
exit0:  call puts
        mov  ax,4C00h
        int  21h
usage:  mov  dx,m_use
        jmp  short fail
nodrv:  mov  dx,m_nodrv
        jmp  short fail
notin:  mov  dx,m_notin
        jmp  exit0
noip:   mov  dx,m_noip
        jmp  short fail
noacc:  mov  dx,m_noacc
        jmp  short fail
busy:   mov  dx,m_busy
fail:   push cs
        pop  ds
        call puts
        mov  ax,4C01h
        int  21h

puts:   mov  ah,9
        int  21h
        ret
putip:  mov  cx,4                       ; EAX = address in network order
.l:     push eax
        push cx
        xor  ah,ah
        mov  bl,100
        div  bl
        mov  bh,ah
        or   al,al
        jz   .t
        call .d
        mov  al,bh
        aam
        xchg al,ah
        call .d
        jmp  short .o
.t:     mov  al,bh
        aam
        xchg al,ah
        or   al,al
        jz   .o
        call .d
.o:     mov  al,bh
        aam
        call .d
        pop  cx
        cmp  cl,1
        je   .n
        mov  dl,'.'
        mov  ah,2
        int  21h
.n:     pop  eax
        shr  eax,8
        loop .l
        ret
.d:     push ax
        add  al,'0'
        mov  dl,al
        mov  ah,2
        int  21h
        pop  ax
        ret

access: push cs
        pop  es
        mov  di,rcv
        mov  cx,2
        mov  bx,-1
        xor  dl,dl
        mov  ax,0201h
        int  60h
        push cs
        pop  ds
        ret

; DI = 'NAME=',0 -> ES:SI = value (CF=1: none)
getenv: mov  es,[2Ch]
        xor  si,si
.v:     cmp  byte [es:si],0
        je   .no
        mov  bx,di
        push si
.c:     mov  al,[bx]
        or   al,al
        jz   .hit
        cmp  al,[es:si]
        jne  .nx
        inc  bx
        inc  si
        jmp  .c
.hit:   pop  ax
        clc
        ret
.nx:    pop  si
.s:     inc  si
        cmp  byte [es:si-1],0
        jne  .s
        jmp  .v
.no:    stc
        ret

; DS:DX = name -> file in fil (zero terminated), CF=1: error
load:   mov  ax,3D00h
        int  21h
        jc   .r
        mov  bx,ax
        mov  dx,fil
        mov  cx,FILMAX
        mov  ah,3Fh
        int  21h
        pushf
        mov  si,ax
        mov  ah,3Eh
        int  21h
        popf
        jc   .r
        mov  byte [fil+si],0
.r:     ret

; EAX = address from the IPADDR line of the mTCP configuration file
getip:  mov  di,m_cfg
        call getenv
        jc   .r
        mov  di,nam
.c:     mov  al,[es:si]
        inc  si
        mov  [di],al
        inc  di
        or   al,al
        jnz  .c
        mov  dx,nam
        call load
        jc   .r
        mov  si,fil
.line:  mov  di,m_ipad
        mov  bx,si
.k:     mov  al,[di]
        or   al,al
        jz   .val
        mov  ah,[bx]
        and  ah,0DFh                    ; upper case
        cmp  al,ah
        jne  .next
        inc  di
        inc  bx
        jmp  .k
.next:  lodsb
        or   al,al
        jz   .bad
        cmp  al,10
        jne  .next
        jmp  .line
.val:   mov  si,bx
        mov  cx,4
.sp:    lodsb
        cmp  al,' '
        je   .sp
        cmp  al,9
        je   .sp
        dec  si
        xor  edx,edx
.oct:   xor  bx,bx
        xor  di,di
.dig:   lodsb
        sub  al,'0'
        cmp  al,9
        ja   .od
        xor  ah,ah
        imul bx,bx,10
        add  bx,ax
        inc  di
        jmp  .dig
.od:    or   di,di
        jz   .bad
        cmp  bx,255
        ja   .bad
        mov  dl,bl
        ror  edx,8
        loop .oct
        mov  eax,edx
        clc
        ret
.bad:   stc
.r:     ret

; session number, different after every load: date, time, clock and the 8254 counter
rnd:    mov  ah,2
        int  1Ah
        push cx
        push dx
        mov  ah,4
        int  1Ah
        push cx
        push dx
        pop  eax
        pop  ebx
        imul eax,eax,9E3779B1h
        add  eax,ebx
        imul eax,eax,9E3779B1h
        xor  bx,bx
        mov  es,bx
        add  eax,[es:46Ch]
        mov  ebx,eax
        xor  al,al
        out  43h,al
        in   al,40h
        mov  ah,al
        in   al,40h
        movzx eax,ax
        add  eax,ebx
        imul eax,eax,9E3779B1h
        mov  [session],eax
        ret

; the card's IRQ: a vector pointing into the memory block that holds the driver
findirq:
        mov  ax,[old60]
        shr  ax,4
        add  ax,[old60+2]
        mov  dx,ax                      ; DX = the driver's paragraph
        mov  ah,52h
        int  21h
        mov  ax,[es:bx-2]
.m:     mov  es,ax
        inc  ax
        mov  bx,ax                      ; BX..CX = block
        mov  cx,ax
        add  cx,[es:3]
        cmp  dx,bx
        jb   .same
        cmp  dx,cx
        jb   .got
        cmp  byte [es:0],'M'
        mov  ax,cx
        je   .m
.same:  mov  bx,[old60+2]               ; outside the block list (e.g. UMB): the same segment
        mov  cx,bx
        add  cx,1000h
.got:   xor  ax,ax
        mov  es,ax
        mov  si,irqs
.v:     lodsb
        cmp  al,-1
        je   .r
        mov  ah,al
        call irqvec
        mov  dx,[es:di]
        shr  dx,4
        add  dx,[es:di+2]
        cmp  dx,bx
        jb   .v
        cmp  dx,cx
        jae  .v
        mov  [nicirq],ah
        mov  [hooks.irq],di
.r:     ret
irqvec: xor  bp,bp                      ; AL = IRQ -> DI = vector address (0-7: INT 08h, 8-15: INT 70h)
        cmp  al,8
        jb   .lo
        mov  bp,60h*4
.lo:    movzx di,al
        shl  di,2
        lea  di,[di+bp+20h]
        ret
irqs    db 3,4,5,7,10,11,12,15,2,9,14,6,-1

hooks:                                  ; vector address, where the old one is, new routine
.irq    dw 0,oldirq,irqh
        dw 08h*4,old08,i08
        dw 13h*4,old13,i13
        dw 28h*4,old28,i28
        dw 60h*4,old60,i60
        dw -1
unl     db 0
t_ip    db 08h,00h
t_arp   db 08h,06h
m_sig   db 'PKT DRVR',0,'PUPPET'
m_cfg   db 'MTCPCFG=',0
m_tmp   db 'TMP=',0
m_ipad  db 'IPADDR',0
m_ok    db 'Remote control is on: $'
m_port  db ', UDP port 19930.',13,10,'$'
m_noirq db '(Card interrupt not found, replies will be slower.)'
m_crlf  db 13,10,'$'
m_upd   db 'Remote control: new address $'
m_gone  db 'Remote control is off.',13,10,'$'
m_notin db 'Remote control is not on.',13,10,'$'
m_busy  db 'Cannot unload: another resident program was loaded after this one.',13,10,'$'
m_nodrv db 'No packet driver at INT 60h. Type NETUP.',13,10,'$'
m_noip  db 'No IP address in the %MTCPCFG% file.',13,10,'$'
m_noacc db 'The driver would not hand over IP or ARP packets.',13,10,'$'
m_use   db 'PUPPET     turns remote control on or refreshes its IP address',13,10
        db 'PUPPET /u  turns it off',13,10,'$'
FILMAX  equ 4000
nam     equ $                           ; scratch space, used only while loading
fil     equ $+132
