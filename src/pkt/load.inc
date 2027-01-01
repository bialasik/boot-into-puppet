; load.inc - loading/uninstalling (non-resident part, moved above the buffers)
; The card supplies: pcitab, hw_probe (MAC), hw_init (buffers, media), hw_start, INIT_BASE, m_help
section .text
boot:   cld
        mov  si,init_src+(init_end-init_start)-1
        mov  di,init_end-1
        mov  cx,init_end-init_start
        std
        rep  movsb                      ; copy from the end: the areas may overlap
        cld
        jmp  init_start
align 16
init_src:
section .init follows=.text vstart=INIT_BASE align=16
init_start:
        mov  dx,m_banner
        call print
        call parse
        jc   fail
        cmp  byte [opt_u],0
        jne  uninstall
        call findpkt                    ; interrupt free?
        mov  dx,m_busy
        jnc  fail
%ifdef HAVE_ISA
        cmp  word [isaio],0             ; /i:port
        jne  .isa
%endif
%ifdef HAVE_EISA
        cmp  byte [eslot],0             ; /s:slot
        jne  .eisa
%endif
        call pci_check
        mov  dx,m_nopci
        jc   .eisa
        call pci_find
        mov  dx,m_nocard
        jc   .eisa
        mov  [card],bx
        mov  dx,[bx+6]
        call print
        call pci_setup
        jc   fail
%ifndef PIO
        test byte [newcmd],4
        mov  dx,m_nobm
        jz   fail
%endif
        jmp  .have
.eisa:
%ifdef HAVE_EISA
        cmp  word [wantbdf],-1
        jne  fail
        call eisa_find
        jc   fail
        mov  [card],bx
        mov  dx,[bx+6]
        call print
        call eisa_setup
        jc   fail
%else
        jmp  fail
%endif
%ifdef HAVE_ISA
        jmp  .have
.isa:   call isa_setup
        jc   fail
%endif
.have:  call hw_probe
        jc   fail
        call showinfo
        call hw_init
        jc   fail
        ; vectors
        xor  ax,ax
        mov  es,ax
        movzx bx,byte [irq]
        add  bl,8
        cmp  bl,16
        jb   .v
        add  bl,60h
.v:     shl  bx,2
        mov  [irqvec],bx
        cli
        mov  eax,[es:bx]
        mov  [oldirq],eax
        mov  word [es:bx],irq_entry
        mov  [es:bx+2],cs
        movzx bx,byte [intno]
        shl  bx,2
        mov  eax,[es:bx]
        mov  [oldint],eax
        mov  word [es:bx],pkt_entry
        mov  [es:bx+2],cs
        push cs
        pop  es
        ; unmask the IRQ
        mov  cl,[irq]
        mov  dx,21h
        cmp  cl,8
        jb   .p
        in   al,dx
        and  al,0FBh                    ; cascade
        out  dx,al
        mov  dl,0A1h
        sub  cl,8
.p:     mov  ah,1
        shl  ah,cl
        in   al,dx
        test al,ah
        setnz [wasmask]
        not  ah
        and  al,ah
        mov  [tmpmask],al
        ; chain only when somebody already uses this line (the BIOS could mask it)
        cmp  byte [wasmask],0
        jne  .noch
        cmp  word [oldirq+2],0F000h
        jae  .noch
        mov  byte [chain],1
.noch:  push dx
        call hw_start
        pop  dx
        mov  al,[tmpmask]
        out  dx,al
        sti
        mov  dx,m_ok
        call print
        mov  es,[2Ch]
        mov  ah,49h
        int  21h
        mov  dx,(INIT_BASE+15)/16
        mov  ax,3100h
        int  21h
fail:   call print
        mov  ax,4C01h
        int  21h

uninstall:
        call findpkt
        jc   .none
        mov  al,[intno]
        mov  [.i1+1],al
        mov  [.i2+1],al
        mov  ax,0201h                   ; handle for an unused type
        mov  bx,-1
        xor  dl,dl
        mov  cx,2
        mov  si,.type
        mov  di,.recv
.i1:    int  60h
        jc   .err
        mov  bx,ax
        mov  ah,5
.i2:    int  60h
        jc   .err
        mov  dx,m_gone
        call print
        mov  ax,4C00h
        int  21h
.none:  mov  dx,m_none
        jmp  fail
.err:   mov  dx,m_cant
        jmp  fail
.type   db 0FFh,0FEh
.recv:  xor  di,di
        mov  es,di
        retf
; CF=0 when there is a packet driver at [intno]
findpkt:push es
        xor  ax,ax
        mov  es,ax
        movzx bx,byte [intno]
        shl  bx,2
        les  di,[es:bx]
        add  di,3
        mov  si,pkt_entry+3
        mov  cx,8
        repe cmpsb
        pop  es
        je   .y
        stc
        ret
.y:     clc
        ret

parse:  mov  si,81h
.n:     lodsb
        cmp  al,' '
        je   .n
        cmp  al,9
        je   .n
        cmp  al,13
        je   .ok
        cmp  al,'/'
        je   .sw
        cmp  al,'-'
        je   .sw
        dec  si
        call hexnum
        jc   .bad
        cmp  ax,60h
        jb   .bad
        cmp  ax,7Fh
        ja   .bad
        mov  [intno],al
        jmp  .n
.sw:    lodsb
        or   al,20h
        cmp  al,'u'
        jne  .s2
        mov  byte [opt_u],1
        jmp  .n
.s2:    cmp  al,'n'
        jne  .s3
        call colon
        jc   .bad
        call hexnum
        jc   .bad
        dec  al
        mov  [cardno],al
        jmp  .n
.s3:    cmp  al,'d'
        jne  .s4
        call colon
        jc   .bad
        call hexnum
        jc   .bad
        mov  [wantbdf],ax
        jmp  .n
.s4:
%ifdef HAVE_EISA
        cmp  al,'s'
        jne  .s5
        call colon
        jc   .bad
        call hexnum
        jc   .bad
        mov  [eslot],al
        jmp  .n
.s5:
%endif
%ifdef HAVE_ISA
        cmp  al,'i'
        jne  .s6
        call colon
        jc   .bad
        call hexnum
        jc   .bad
        mov  [isaio],ax
        jmp  .n
.s6:    cmp  al,'q'                     ; IRQ in decimal
        jne  .s7
        call colon
        jc   .bad
        call hexnum
        jc   .bad
        mov  ah,al
        shr  ah,4
        and  al,15
        aad
        mov  [irq],al
        jmp  .n
.s7:
%endif
        cmp  al,'m'
        jne  .bad
        call colon
        jc   .bad
        mov  bx,mediatab
.m:     mov  di,[bx]
        or   di,di
        jz   .bad
        push si
.c:     mov  al,[di]
        or   al,al
        jz   .hit
        mov  ah,[si]
        or   ah,20h
        cmp  al,ah
        jne  .mn
        inc  si
        inc  di
        jmp  .c
.mn:    pop  si
        add  bx,4
        jmp  .m
.hit:   pop  ax
        mov  ax,[bx+2]
        mov  [opt_m],al
        jmp  .n
.ok:    clc
        ret
.bad:   mov  dx,m_help
        stc
        ret
colon:  lodsb
        cmp  al,':'
        je   .k
        cmp  al,'='
        je   .k
        stc
        ret
.k:     clc
        ret
showinfo:
%ifdef MMIO
        cmp  byte [mmio],0
        je   .io
        mov  dx,m_mem
        call print
        mov  ax,[membase+2]
        call hex16
        mov  ax,[membase]
        jmp  .adr
.io:
%endif
        mov  dx,m_io
        call print
        mov  ax,[io]
.adr:   call hex16
        mov  dx,m_irq
        call print
        mov  al,[irq]
        call dec8
        mov  dx,m_mac
        call print
        mov  si,mac
        mov  cx,6
.m:     lodsb
        call hex8
        cmp  cl,1
        je   .e
        mov  al,':'
        call putc
.e:     loop .m
%ifndef PIO
        test byte [oldcmd],4
        jnz  .b
        mov  dx,m_bmon
        call print
.b:
%endif
        ret
%include "util.inc"

m_banner db DRVNAME,' - Puppet',13,10,'$'
m_busy   db 'Error: this interrupt already has a packet driver.',13,10,'$'
m_nopci  db 'Error: no PCI BIOS.',13,10,'$'
m_nocard db 'No supported card found.',13,10,'$'
m_noio   db 13,10,'Error: the BIOS assigned no I/O ports.',13,10,'$'
m_noirq  db 13,10,'Error: the BIOS assigned no IRQ.',13,10,'$'
m_nobm   db 13,10,'Error: cannot enable bus mastering, which this card needs.',13,10,'$'
m_io     db ': I/O $'
m_irq    db ', IRQ $'
%ifdef MMIO
m_mem    db ': memory $'
%endif
m_mac    db ', MAC $'
m_bmon   db 13,10,'The BIOS left bus mastering off - enabled now.$'
m_ok     db 13,10,'Driver loaded.',13,10,'$'
m_gone   db 'Driver removed.',13,10,'$'
m_none   db 'No packet driver at this interrupt.',13,10,'$'
m_cant   db 'Cannot remove: the driver is in use.',13,10,'$'
opt_u    db 0
opt_m    db 0FFh
cardno   db 0
%ifdef HAVE_EISA
eslot    db 0
%endif
%ifdef HAVE_ISA
isaio    dw 0
%endif
seen     db 0
tmpmask  db 0
align 2
wantbdf  dw 0FFFFh
card     dw 0
pcibdf   dw 0
oldcmd   dw 0
newcmd   dw 0
pcisave  times 7 dd 0
