; NETDET - detects the network card and writes a .BAT file with the command that loads its driver
;   NETDET n FILE.BAT   n-th card found; errorlevel 0 = there is one, 1 = no more, 2 = error
;   NETDET /c           errorlevel 0 when a packet driver is running at INT 60h
; Order: Micro Channel or PCI, EISA, ISA PnP, and only when that fails - probing the ports of old ISA cards.
bits 16
cpu 386
org 100h
%macro INB 1
        mov  dx,[io]
        add  dx,%1
        in   al,dx
%endmacro
%macro OUTB 2
        mov  dx,[io]
        add  dx,%1
        mov  al,%2
        out  dx,al
%endmacro

start:  cld
        mov  si,81h
        call skipsp
        cmp  al,'/'
        je   check
        sub  al,'1'
        cmp  al,8
        ja   usage
        inc  al
        mov  [want],al
        inc  si
        call skipsp
        mov  di,fname
.f:     lodsb
        cmp  al,' '
        jbe  .fe
        stosb
        cmp  di,fname+63
        jb   .f
.fe:    cmp  byte [fname],0
        je   usage
        call scan_mca
        jnc  .none
        call scan_pci
        call scan_eisa
        call scan_pnp
        call scan_isa
.none:        mov  ax,4C01h
        int  21h
usage:  mov  dx,m_usage
        call print
        mov  ax,4C02h
        int  21h
skipsp: lodsb
        cmp  al,' '
        je   skipsp
        cmp  al,9
        je   skipsp
        dec  si
        ret
check:  xor  ax,ax
        mov  es,ax
        les  di,[es:60h*4]
        add  di,3
        mov  si,m_sig
        mov  cx,8
        repe cmpsb
        setne al
        mov  ah,4Ch
        int  21h

; --- found: [tpl] = command template, [nam] = name, [io] [irq] [mem] [pcibdf] ---
found:  inc  byte [cnt]
        mov  al,[cnt]
        cmp  al,[want]
        je   emit
        ret
emit:   push cs
        pop  es
        mov  dx,m_found
        call print
        mov  si,[nam]
        call putz
        mov  di,outbuf
        mov  si,m_set
        call cat
        mov  si,[nam]
        call cat
        mov  ax,0A0Dh
        stosw
        mov  [cmdp],di
        mov  si,[tpl]
.l:     lodsb
        or   al,al
        jz   .e
        cmp  al,6
        jbe  .esc
        stosb
        jmp  .l
.esc:   cmp  al,1
        jne  .e2
        mov  al,[irq]                   ; 1 = IRQ in decimal
        aam
        or   ah,ah
        jz   .one
        xchg al,ah
        add  al,'0'
        stosb
        mov  al,ah
.one:   add  al,'0'
        stosb
        jmp  .l
.e2:    cmp  al,6                       ; 6 = EISA slot
        jne  .e3
        mov  al,[eslot]
        cmp  al,10
        sbb  al,69h
        das
        stosb
        jmp  .l
.e3:    cmp  al,5                       ; 5 = DMA channel
        mov  ah,al
        mov  al,[dma]
        je   .one
        mov  al,ah
        mov  bx,[io]                    ; 2 = I/O, 3 = memory segment, 4 = PCI address
        cmp  al,2
        je   .hex
        mov  bx,[mem]
        cmp  al,3
        je   .hex
        mov  bx,[pcibdf]
.hex:   mov  cx,4
.h:     rol  bx,4
        mov  al,bl
        and  al,15
        cmp  al,10
        sbb  al,69h
        das
        stosb
        loop .h
        jmp  .l
.e:     mov  byte [di],'$'
        mov  dx,m_cmd
        call print
        mov  dx,[cmdp]
        call print
        mov  dx,m_crlf
        call print
        mov  ax,0A0Dh
        stosw
        mov  ah,3Ch
        xor  cx,cx
        mov  dx,fname
        int  21h
        jc   .err
        mov  bx,ax
        mov  cx,di
        mov  dx,outbuf
        sub  cx,dx
        mov  ah,40h
        int  21h
        jc   .err
        mov  ah,3Eh
        int  21h
        jc   .err
        mov  ax,4C00h
        int  21h
.err:   mov  dx,m_werr
        call print
        mov  ax,4C02h
        int  21h
cat:    lodsb
        or   al,al
        jz   .r
        stosb
        jmp  cat
.r:     ret
putz:   lodsb
        or   al,al
        jz   .r
        call putc
        jmp  putz
.r:     ret

; known card without a driver: message on the first pass only. DX = name
nodrv:  cmp  byte [want],1
        jne  .r
        push si
        mov  si,dx
        mov  dx,m_found
        call print
        call putz
        mov  dx,m_nodrv
        call print
        pop  si
.r:     ret

; ======================= PCI =======================
scan_pci:
        mov  ax,0B101h
        int  1Ah
        jc   .r
        cmp  edx,20494350h
        jne  .r
        or   ah,ah
        jnz  .r
        mov  byte [haspci],1
        mov  [lastbus],cl
        mov  word [pcibdf],0
.dev:   xor  di,di
        call pci_rd16
        cmp  cx,-1
        je   .none
        or   cx,cx
        jz   .none
        mov  [vid],cx
        mov  di,2
        call pci_rd16
        mov  [did],cx
        mov  di,0Ah
        call pci_rd16
        mov  [class],cx
        mov  di,3Ch
        call pci_rd16
        or   ch,ch
        jz   .nirq
        cmp  cl,15
        ja   .nirq
        xor  ch,ch
        bts  [pciirq],cx
.nirq:  test byte [pcibdf],7
        jnz  .m
        mov  di,0Eh
        call pci_rd8
        mov  [multi],cl
.m:     call pcimatch
.next:  inc  word [pcibdf]
        jz   .r
        test byte [pcibdf],7
        jz   .bus
        test byte [multi],80h
        jnz  .dev
        or   byte [pcibdf],7
        inc  word [pcibdf]
        jz   .r
.bus:   mov  al,[pcibdf+1]
        cmp  al,[lastbus]
        jbe  .dev
.r:     ret
.none:  test byte [pcibdf],7
        jnz  .next
        mov  byte [multi],0
        jmp  .next

pcimatch:
        mov  bx,pcitab
.l:     mov  ax,[bx]
        or   ax,ax
        jz   .unk
        cmp  ax,[vid]
        jne  .n
        mov  ax,[bx+2]
        cmp  ax,[did]
        je   .hit
.n:     add  bx,8
        jmp  .l
.hit:   mov  ax,[bx+4]
        mov  dx,[bx+6]
        mov  [tpl],ax
        mov  [nam],dx
        or   ax,ax
        jz   nodrv
        call pci_setup                  ; wake it up, enable I/O and bus mastering
        jc   .err
        cmp  word [tpl],t_e1000
        je   pro1000
        mov  dx,m_noio
        cmp  word [io],0
        jne  found
.err:   cmp  byte [want],1              ; no I/O or IRQ: show the reason, keep looking
        jne  .r
        push dx
        mov  dx,m_found
        call print
        mov  si,[nam]
        call putz
        pop  dx
        jmp  print
.unk:   cmp  word [class],0200h
        jne  .r
        cmp  byte [want],1
        jne  .r
        mov  dx,m_unk
        call print
        mov  ax,[vid]
        call hex16
        mov  al,':'
        call putc
        mov  ax,[did]
        call hex16
        mov  dx,m_crlf
        jmp  print
.r:     ret

; PRO/1000: our driver, and if it fails Intel's (it does not know every chip and needs I/O ports)
pro1000:call found
        cmp  word [io],0
        je   .r
        mov  si,.intel
.l:     lodsw
        or   ax,ax
        jz   .r
        cmp  ax,[did]
        jne  .l
        mov  word [tpl],t_e1int
        jmp  found
.r:     ret
.intel  dw 1008h,100Ch,100Dh,100Eh,1015h,1016h,1017h,101Eh,100Fh,1013h,1018h,1078h,107Ch,1019h,101Ah,0

; ======================= EISA =======================
scan_eisa:
        call eisa_check
        jc   .r
        mov  bx,1
.s:     call eisa_id
        jc   .n
        mov  si,eisatab
.t:     cmp  word [si],0
        je   .n
        cmp  ax,[si]
        jne  .x
        mov  cx,dx
        xor  cx,[si+2]
        and  cx,0F0FFh                  ; without the revision number
        jnz  .x
        push bx
        mov  [eslot],bl
        mov  ax,[si+4]
        mov  dx,[si+6]
        mov  [tpl],ax
        mov  [nam],dx
        or   ax,ax
        jz   .nd
        cmp  ax,t_es32
        je   es3210
        call found
.pop:   pop  bx
        jmp  .n
.nd:    call nodrv
        jmp  .pop
.x:     add  si,8
        jmp  .t
.n:     inc  bx
        cmp  bl,16
        jb   .s
.r:     ret

; Racal-Interlan ES3210: the driver wants the IRQ and the memory address, which the EISA setup wrote to the card
es3210: mov  dh,bl
        shl  dh,4
        mov  dl,80h
        or   dh,0Ch                     ; nC80h
        mov  [io],dx
        INB  41h
        mov  ah,al
        INB  40h
        mov  byte [irq],3               ; nothing set
        test ah,7
        jz   .l
        movzx bx,ah
        and  bl,7
        mov  al,[bx+.hi-1]
        jmp  .i
.l:     and  ax,8FEh
        jz   .d
        mov  cl,al
        mov  al,15
        or   cl,cl
        jz   .i
        movzx bx,cl
        bsf  bx,bx
        mov  al,[bx+.lo]
.i:     mov  [irq],al
.d:     INB  42h
        and  ax,7
        shl  ax,10
        add  ah,0C0h
        mov  [mem],ax
        call found
        jmp  scan_eisa.pop
.lo     db 3,4,5,6,7,9,10
.hi     db 11,12,0,14,0,0,0

; ======================= ISA PnP =======================
pnpw:   mov  dx,279h                    ; AL = register, AH = value
        out  dx,al
        mov  al,ah
        mov  dx,0A79h
        out  dx,al
        ret
pnpr:   mov  dx,279h
        out  dx,al
        mov  dx,[rdp]
        in   al,dx
        ret
pnpkey: mov  ax,0202h                   ; to the "wait for key" state, then the key
        call pnpw
        mov  dx,279h
        xor  al,al
        out  dx,al
        out  dx,al
        mov  al,6Ah
        mov  cx,32
.l:     out  dx,al
        mov  ah,al
        shr  ah,1
        xor  al,ah
        and  al,1
        ror  al,1
        or   al,ah
        loop .l
        ret
us250:  push cx
        mov  cx,17
        call ticks
        pop  cx
        ret
ms1:    push cx
        mov  cx,1
        call delay_ms
        pop  cx
        ret
; set the read port and start isolation
pnprdp: mov  ax,0003h                   ; wake the cards without a number
        call pnpw
        mov  ax,[rdp]
        shr  ax,2
        mov  ah,al
        xor  al,al
        call pnpw
        call ms1
        mov  dx,279h
        mov  al,1
        out  dx,al
        jmp  ms1

scan_pnp:
        mov  word [rdp],213h
.try:   mov  byte [csn],0
        call pnpkey
        mov  ax,0402h                   ; clear the card numbers (without resetting the configuration)
        call pnpw
        call ms1
        call ms1
        call pnpkey
.iso:   call pnprdp
        mov  bl,6Ah                     ; LFSR checksum
        mov  cx,64
.b:     call .bit                       ; AL = 0/1
        mov  ah,bl
        shr  ah,1
        xor  bl,ah
        and  bl,1
        xor  bl,al
        ror  bl,1
        or   bl,ah
        loop .b
        mov  cx,8
.c:     call .bit
        shr  al,1
        rcr  bh,1
        loop .c
        or   bl,bl
        jz   .end
        cmp  bl,bh
        jne  .end
        inc  byte [csn]
        mov  al,6
        mov  ah,[csn]
        call pnpw
        call us250
        cmp  byte [csn],16
        jb   .iso
.end:   cmp  byte [csn],0
        jne  .cards
        add  word [rdp],20h             ; maybe the port was taken
        cmp  word [rdp],3FFh
        jb   .try
        jmp  .done
.bit:   mov  dx,[rdp]
        in   al,dx
        mov  ah,al
        call us250
        in   al,dx
        call us250
        cmp  ax,55AAh
        sete al
        ret
.cards: mov  al,[csn]
        mov  [ncards],al
        mov  byte [csn],1
.card:  call pnpkey
        call pnpcard
        inc  byte [csn]
        mov  al,[csn]
        cmp  al,[ncards]
        jbe  .card
.done:  mov  ax,0202h
        jmp  pnpw

ticks:  push ax                         ; CX x 15 us
        push bx
        push dx
        mov  dx,cx
        call delay_t
        pop  dx
        pop  bx
        pop  ax
        ret

resb:   push cx                         ; next byte of the resource description
        push dx
        xor  cx,cx
.w:     mov  al,5
        call pnpr
        test al,1
        jnz  .k
        loop .w
        mov  byte [reserr],1
.k:     mov  al,4
        call pnpr
        pop  dx
        pop  cx
        ret

; goes through the logical devices of card [csn]
pnpcard:mov  al,3
        mov  ah,[csn]
        call pnpw
        call ms1
        mov  byte [reserr],0
        mov  word [tpl],0
        mov  byte [ldn],0FFh
        call rdid                       ; card identifier
        call pnpid
        mov  cx,5
.sk:    call resb
        loop .sk
.tag:   cmp  byte [reserr],0
        jne  .end
        call resb
        test al,80h
        jnz  .large
        mov  ah,al
        and  ax,7807h
        movzx cx,al
        shr  ah,3
        cmp  ah,0Fh
        je   .end
        cmp  ah,2
        je   .ldev
        cmp  ah,3
        je   .compat
        cmp  ah,4
        je   .irq
        cmp  ah,8
        je   .io
        cmp  ah,9
        je   .fio
.skip:  jcxz .tag
        call resb
        dec  cx
        jmp  .skip
.large: call resb
        mov  cl,al
        call resb
        mov  ch,al
        jmp  .skip
.ldev:  cmp  byte [ldn],0FFh
        je   .ld1
        cmp  word [tpl],0               ; the previous device matched
        jne  .end
.ld1:   inc  byte [ldn]
        mov  word [iomin],0
        mov  word [irqmask],0
.compat:sub  cx,4
        call rdid
        call pnpid
        jmp  .skip
.irq:   sub  cx,2
        call resb
        or   [irqmask],al
        call resb
        or   [irqmask+1],al
        jmp  .skip
.io:    cmp  word [iomin],0
        jne  .skip
        call resb
        mov  di,iomin                   ; min, max, step
        mov  cx,5
.iol:   call resb
        stosb
        loop .iol
        mov  byte [di],0
        mov  cx,1
        jmp  .skip
.fio:   cmp  word [iomin],0
        jne  .skip
        call resb
        mov  bl,al
        call resb
        mov  bh,al
        mov  [iomin],bx
        mov  [iomax],bx
        mov  word [iostep],20h
        mov  cx,1
        jmp  .skip
.end:   cmp  word [tpl],0
        je   .r
        mov  al,7
        mov  ah,[ldn]
        call pnpw
        mov  al,60h
        call pnpr
        mov  ah,al
        mov  al,61h
        push ax
        call pnpr
        pop  bx
        mov  bl,al
        mov  [io],bx
        mov  al,70h
        call pnpr
        and  al,0Fh
        mov  [irq],al
        mov  al,30h
        call pnpr
        and  al,1
        jz   .assign
        cmp  word [io],0
        je   .assign
        cmp  byte [irq],0
        jne  .go
.assign:call pickio
        jc   .r
        call pickirq
        jc   .r
        mov  al,60h
        mov  ah,[io+1]
        call pnpw
        mov  al,61h
        mov  ah,[io]
        call pnpw
        mov  al,70h
        mov  ah,[irq]
        call pnpw
        mov  ax,0271h                   ; rising edge
        call pnpw
        mov  ax,0130h                   ; activate
        call pnpw
        call ms1
.go:    mov  bx,[npnp]                  ; remember: this is not a separate ISA card
        cmp  bx,8
        jae  .full
        inc  word [npnp]
        add  bx,bx
        mov  ax,[io]
        mov  [bx+pnpios],ax
.full:  push word [csn]
        mov  ax,0202h
        call pnpw
        call found
        pop  word [csn]
.r:     ret
rdid:   mov  di,idbuf
        push cx
        mov  cx,4
.l:     call resb
        stosb
        loop .l
        pop  cx
        ret
pnpid:  mov  bx,pnptab
        mov  eax,[idbuf]
.l:     cmp  dword [bx],0
        je   .r
        cmp  eax,[bx]
        je   .h
        add  bx,8
        jmp  .l
.h:     mov  ax,[bx+4]
        mov  dx,[bx+6]
        or   ax,ax
        jz   nodrv
        mov  [tpl],ax
        mov  [nam],dx
.r:     ret

; free I/O range (32 ports reading as FFh) from [iomin]..[iomax]
pickio: mov  si,.pref
.p:     lodsw
        or   ax,ax
        jz   .scan
        cmp  ax,[iomin]
        jb   .p
        cmp  ax,[iomax]
        ja   .p
        call .free
        jc   .p
        ret
.scan:  mov  ax,[iomin]
        or   ax,ax
        jz   .no
.s:     call .free
        jnc  .r
        movzx bx,byte [iostep]
        or   bx,bx
        jz   .no
        add  ax,bx
        cmp  ax,[iomax]
        jbe  .s
.no:    stc
.r:     ret
.free:  mov  [io],ax
        push ax
        mov  dx,ax
        mov  cx,32
.f:     in   al,dx
        inc  al
        jnz  .busy
        inc  dx
        loop .f
        pop  ax
        clc
        ret
.busy:  pop  ax
        stc
        ret
.pref   dw 300h,320h,340h,280h,2A0h,0

; free IRQ from [irqmask]: not PCI, not COM, not a PS/2 mouse
pickirq:mov  si,.order
.l:     lodsb
        or   al,al
        jz   .no
        movzx cx,al
        bt   [irqmask],cx
        jnc  .l
        bt   [pciirq],cx
        jc   .l
        cmp  byte [haspci],0            ; a line set to level belongs to PCI
        je   .ne
        mov  dx,4D1h
        in   al,dx
        mov  ah,al
        dec  dx
        in   al,dx
        bt   ax,cx
        jc   .l
.ne:    push es
        mov  ax,40h
        mov  es,ax
        mov  al,cl
        cmp  al,3
        jne  .n3
        cmp  word [es:2],0
        jne  .usd
.n3:    cmp  al,4
        jne  .n4
        cmp  word [es:0],0
        jne  .usd
.n4:    cmp  al,12
        jne  .ok
        test byte [es:10h],4
        jnz  .usd
.ok:    pop  es
        mov  [irq],cl
        clc
        ret
.usd:   pop  es
        jmp  .l
.no:    stc
        ret
.order  db 10,5,11,9,3,7,15,12,4,0

; ======================= old ISA cards =======================
scan_isa:
        call is_znote
        mov  bp,is_3c515
        mov  si,l_515
        call each
        call is_3c509
        mov  bp,is_exp16
        mov  si,l_exp16
        call each
        mov  bp,is_pro10
        mov  si,l_pro10
        call each
        mov  bp,is_hp                   ; recognised by reading only
        mov  si,l_hp
        call each
        mov  bp,is_hpp
        mov  si,l_hp
        call each
        mov  bp,is_il
        mov  si,l_il
        call each
        mov  bp,is_depca
        mov  si,l_depca
        call each
        mov  bp,is_at17
        mov  si,l_at17
        call each
        mov  bp,is_wd
        mov  si,l_wd
        call each
        mov  bp,is_3c503
        mov  si,l_503
        call each
        mov  bp,is_lance
        mov  si,l_lance
        call each
        mov  bp,is_ne
        mov  si,l_ne
        call each
        mov  bp,is_3c501                ; from here on the probes write to ports
        mov  si,l_501
        call each
        call id507
        mov  bp,is_3c507
        mov  si,l_507
        call each
        mov  bp,is_3c505
        mov  si,l_505
each:   lodsw                           ; call BP for every address in the SI list
        or   ax,ax
        jz   .r
        mov  cx,[npnp]                  ; addresses of cards already found are skipped
        mov  di,pnpios
        jcxz .go
        repne scasw
        je   each
.go:    mov  [io],ax
        push si
        push bp
        push ax
        push word [cnt]
        call bp
        pop  cx
        pop  ax
        cmp  cl,[cnt]
        je   .n
        mov  bx,[npnp]
        cmp  bx,8
        jae  .n
        inc  word [npnp]
        add  bx,bx
        mov  [bx+pnpios],ax
.n:     pop  bp
        pop  si
        jmp  each
.r:     ret
l_515   dw 300h,320h,340h,360h,280h,2A0h,2C0h,2E0h,200h,220h,240h,260h,380h,3A0h,3C0h,3E0h
        dw 100h,120h,140h,160h,180h,1A0h,1C0h,1E0h,0
l_exp16 dw 300h,310h,320h,340h,270h,0
l_pro10 dw 300h,210h,240h,280h,2C0h,200h,320h,340h,360h,220h,230h,250h,260h,270h,290h,2A0h,2B0h,2D0h,2E0h
        dw 310h,330h,350h,380h,390h,0
l_wd    dw 280h,300h,240h,380h,2A0h,2C0h,2E0h,320h,340h,360h,0
l_503   dw 300h,310h,330h,350h,250h,280h,2A0h,2E0h,0
l_lance dw 300h,320h,340h,360h,0
l_hp    dw 300h,320h,340h,280h,2C0h,200h,240h,0
l_il    dw 300h,360h,320h,340h,280h,200h,220h,240h,260h,2A0h,2C0h,2E0h,380h,0
l_depca dw 300h,200h,0
l_at17  dw 260h,280h,2A0h,240h,340h,320h,380h,300h,0    ; in the order of the chip's configuration register
l_501   dw 300h,280h,0
l_507   dw 300h,320h,340h,280h,0
l_505   dw 300h,280h,310h,0
l_ne    dw 300h,320h,340h,360h,280h,2A0h,2C0h,240h,380h,0

; 3C509: sequence on the identification port, then the manufacturer number from EEPROM
is_3c509:
        mov  dx,110h
.p:     xor  al,al
        out  dx,al
        dec  al
        out  dx,al
        in   al,dx
        test al,1
        jnz  .ok
        add  dx,10h
        cmp  dx,200h
        jb   .p
        ret
.ok:    xor  al,al
        out  dx,al
        out  dx,al
        mov  cx,255
        mov  al,0FFh
.s:     out  dx,al
        shl  al,1
        jnc  .n
        xor  al,0CFh
.n:     loop .s
        mov  al,0D0h                    ; clear the card tags
        out  dx,al
        mov  al,87h                     ; read word 7
        out  dx,al
        call ms1
        call ms1
        mov  cx,16
.b:     in   al,dx
        shr  al,1
        rcl  bx,1
        loop .b
        xor  al,al
        out  dx,al
        out  dx,al
        cmp  bx,6D50h
        jne  .r
        mov  word [tpl],t_3c509
        mov  word [nam],n_3c509
        jmp  found
.r:     ret

; Intel EtherExpress 16: rotating identifier BABAh, read only
is_exp16:
        xor  bx,bx
        mov  cx,4
.l:     push cx
        INB  0Fh
        mov  ah,al
        shr  ah,4
        and  al,3
        shl  al,2
        mov  cl,al
        movzx ax,ah
        shl  ax,cl
        or   bx,ax
        pop  cx
        loop .l
        cmp  bx,0BABAh
        jne  .r
        mov  word [tpl],t_exp16
        mov  word [nam],n_exp16
        jmp  found
.r:     ret
; Intel PRO/10 ISA (82595): rotating counter in bits 6-7
is_pro10:
        INB  2
        mov  ah,al
        and  al,2Ch
        cmp  al,24h
        jne  .r
        mov  cx,3
.l:     in   al,dx
        mov  bl,al
        sub  al,ah
        mov  ah,bl
        and  al,0C0h
        cmp  al,40h
        jne  .r
        loop .l
        mov  bl,7                       ; IRQ map and selection number from EEPROM
        call .ee
        mov  bp,ax
        mov  bl,1
        call .ee
        and  ax,7
        mov  cx,ax
        mov  dx,n_pro10
        or   bp,bp                      ; EPROPKT hangs on an empty map
        jz   nodrv
        cmp  bp,-1
        je   nodrv
        jcxz .low
.skip:  lea  ax,[bp-1]                  ; clear the CX lowest set bits
        and  bp,ax
        jz   nodrv
        loop .skip
.low:   bsf  ax,bp
        cmp  al,2
        jne  .irq
        in   al,0A1h                    ; IRQ 2 is line 9 on an AT, and EPROPKT does not unmask it
        and  al,0FDh
        out  0A1h,al
        xor  al,al                      ; "0" = the driver reads the IRQ from EEPROM itself
.irq:   mov  [irq],al
        mov  word [tpl],t_epro
        mov  word [nam],n_pro10
        call found
        cmp  byte [irq],0
        jne  .2nd
        mov  byte [irq],9
.2nd:   mov  word [tpl],t_lan595         ; other boards with this chip
        jmp  found
.r:     ret
.ee:    OUTB 0,80h                      ; BL = EEPROM word -> AX; bank 2, register 0Ah
        add  dx,0Ah
        mov  al,2
        out  dx,al
        or   bx,180h                    ; 110b and 6 address bits
        shl  bx,7
        mov  cx,9
.o:     mov  al,2
        shl  bx,1
        jnc  .z
        or   al,4
.z:     call .clk
        loop .o
        mov  cx,16
.i:     mov  al,3
        out  dx,al
        call .d
        in   al,dx
        shr  al,4
        rcl  bx,1
        mov  al,2
        out  dx,al
        call .d
        loop .i
        xor  al,al
        out  dx,al
        OUTB 0,0                        ; bank 0
        mov  ax,bx
        ret
.clk:   out  dx,al
        call .d
        or   al,1
        out  dx,al
        call .d
        and  al,~1
        out  dx,al
.d:     push ax
        in   al,61h
        in   al,61h
        in   al,61h
        pop  ax
        ret
; 3C515 outside PnP mode: the resource register at I/O+2002h repeats the address and IRQ, then the manufacturer number from EEPROM
is_3c515:
        mov  dx,[io]
        mov  bx,dx
        add  dx,2002h
        in   ax,dx
        xor  bx,ax
        and  bx,1F0h
        jnz  .r
        and  ax,15
        mov  bx,9EB8h                   ; allowed IRQs
        bt   bx,ax
        jnc  .r
        mov  [irq],al
        add  dx,8
        mov  ax,87h
        out  dx,ax
        mov  cx,200
.w:     call us250
        in   ax,dx
        test ah,2
        jz   .k
        loop .w
        ret
.k:     inc  dx
        inc  dx
        in   ax,dx
        cmp  ax,6D50h
        jne  .r
        mov  word [tpl],t_3c515
        mov  word [nam],n_c515
        jmp  found
.r:     ret

; WD80x3 / SMC Elite: sum of the MAC address in the PROM (I/O+8..15) = FFh, read only
is_wd:  xor  bx,bx                      ; BL = sum, BH = logical OR
        mov  cx,8
        mov  dx,[io]
        add  dx,8
.s:     in   al,dx
        add  bl,al
        or   bh,al
        inc  dx
        loop .s
        cmp  bl,0FFh
        jne  .r
        INB  8
        inc  al
        jz   .r
        INB  9
        inc  al
        jz   .r
        INB  0Ah
        mov  ah,al
        INB  9
        or   al,ah
        jz   .r
        mov  cx,8                       ; first 8 ports = copy of the PROM: old 8003E
        mov  dx,[io]
        mov  byte [old],1
.a:     in   al,dx
        mov  ah,al
        add  dx,8
        in   al,dx
        sub  dx,7
        cmp  al,ah
        je   .a1
        mov  byte [old],0
.a1:    loop .a
        cmp  byte [old],0
        jne  .defm
        INB  7
        and  al,0F0h
        mov  word [tpl],t_smc8
        mov  word [nam],n_ultra
        cmp  al,20h
        je   found
        cmp  al,40h
        je   found
        INB  0                          ; shared memory address
        or   al,al
        jz   .defm
        cmp  al,0FFh
        je   .defm
        mov  ah,al
        INB  5
        and  al,1Fh
        cmp  al,1Fh
        jne  .h
        mov  al,1
.h:     or   al,al
        jnz  .h1
        mov  al,1
.h1:    movzx bx,al                     ; segment = (r0&3F)<<9 + (high<<15)
        shl  bx,15
        movzx ax,ah
        and  al,3Fh
        shl  ax,9
        add  ax,bx
        mov  [mem],ax
        cmp  ax,0A000h
        jae  .irq
.defm:  OUTB 0,0                        ; disconnect the card memory in case a previous driver left it on
        call freeseg                    ; the driver sets the address
.irq:   push word [io]                  ; measure first; only jumperless cards have the registers
        add  word [io],10h
        call irq8390
        pop  word [io]
        jnc  .go
        cmp  byte [old],0
        jne  .go
        INB  1
        cmp  al,0FFh
        je   .go
        and  al,4
        mov  bl,al
        INB  4
        shr  al,5
        and  al,3
        add  bl,al
        xor  bh,bh
        mov  al,[bx+.irqs]
        mov  [irq],al
.go:    mov  word [tpl],t_wd
        mov  word [nam],n_wd
        jmp  found
.r:     ret
.irqs   db 9,3,5,7,10,11,15,4

; 3C503: single bits in the jumper registers (I/O+403h/404h) and the OUI in the PROM
is_3c503:
        INB  403h
        or   al,al
        jz   .r
        mov  ah,al
        dec  ah
        and  ah,al
        jnz  .r
        INB  404h
        mov  ah,al
        dec  ah
        and  ah,al
        jnz  .r
        INB  406h
        mov  [old],al
        OUTB 406h,3
        OUTB 406h,2
        OUTB 406h,6
        INB  0
        mov  ah,al
        INB  1
        push ax
        OUTB 406h,2
        pop  ax
        cmp  ax,0260h
        je   .y
        cmp  ax,0008h
        je   .y
        OUTB 406h,[old]
.r:     ret
.y:     mov  word [irqmask],38h         ; software selected: 5, 3, 4
        call pickirq
        jnc  .go
        mov  byte [irq],5
.go:    mov  word [tpl],t_3c503
        mov  word [nam],n_3c503
        jmp  found

; LANCE / PCnet-ISA: 'WW' signature ('RD' on the NI6510 EtherBlaster) and the STOP bit after a reset
is_lance:
        mov  dx,[io]
        add  dx,0Eh
        in   ax,dx
        cmp  ax,5757h
        je   .ww
        cmp  ax,4452h
        jne  .r
.ww:    add  dx,6                       ; 14h: reset
        in   ax,dx
        xor  ax,ax
        call .csr
        cmp  ax,4
        jne  .r
        mov  word [tpl],t_ne2100        ; plain LANCE
        mov  word [nam],n_lance
        mov  ax,88                      ; the PCnet gives its chip number
        call .csr
        mov  bx,ax
        and  ax,0FFFh
        cmp  ax,3
        jne  .find
        mov  word [tpl],t_pcisa
        mov  word [nam],n_pcisa
.find:  xor  eax,eax                    ; initialisation block: all zeros, empty rings
        mov  di,lblk
        mov  cx,10
        rep  stosd
        mov  ax,cs
        shl  eax,4
        add  eax,lblk
        mov  ebx,eax
        add  ebx,24
        mov  [lblk+16],ebx
        add  ebx,8
        mov  [lblk+20],ebx
        mov  ebx,eax
        mov  byte [irq],5
        mov  byte [dma],5
        in   al,0D0h                    ; skip permanently occupied channels
        and  al,0F0h
        mov  [dbusy],al
        mov  si,.dmas
.d:     lodsb
        or   al,al
        jz   .go                        ; not determined: keep the defaults
        movzx cx,al
        cmp  al,3
        je   .d1
        bt   [dbusy],cx
        jc   .d
.d1:    call .dmaon
        cli
        mov  ax,1                       ; block address
        mov  cx,bx
        call .wcsr
        mov  ax,2
        mov  ecx,ebx
        shr  ecx,16
        call .wcsr
        mov  ax,3
        xor  cx,cx
        call .wcsr
        push bx
        push si
        call irrbase
        pop  si
        pop  bx
        mov  di,ax
        xor  ax,ax
        mov  cx,41h                     ; initialise with an interrupt
        call .wcsr
        mov  cx,5
        call delay_ms
        call irr                        ; the line first: reading CSR0 may drop it
        not  di
        and  ax,di
        and  ax,9EB8h
        mov  di,ax
        xor  ax,ax
        call .csr
        mov  bp,ax
        xor  ax,ax                      ; stop, then release DMA
        mov  cx,7F04h
        call .wcsr
        mov  dx,[io]
        add  dx,14h
        in   ax,dx
        push bx
        push si
        call irrbase
        pop  si
        pop  bx
        sti
        mov  al,[si-1]
        call .dmaoff
        test bp,100h                    ; IDON = the chip got the bus
        jz   .d
        mov  al,[si-1]
        mov  [dma],al
        bsf  ax,di
        jz   .go
        mov  [irq],al
.go:    call found
        cmp  word [tpl],t_ne2100
        je   .r
        mov  word [tpl],t_ne2100        ; if PCNTPK fails, the same card with the NE2100 driver
        call found
        mov  dx,[io]                    ; and an Allied Telesis card also with its own
        in   ax,dx
        or   ax,ax
        jnz  .r
        INB  2
        cmp  al,0F4h
        jne  .r
        mov  word [tpl],t_at15
        jmp  found
.r:     ret
.dmas   db 5,6,7,3,0
.dmaon: mov  ah,al
        and  al,3
        or   al,0C0h                    ; cascade mode
        cmp  ah,3
        je   .d3
        out  0D6h,al
        and  al,3
        out  0D4h,al
        ret
.d3:    out  0Bh,al
        and  al,3
        out  0Ah,al
        ret
.dmaoff:cmp  al,3
        je   .f3
        and  al,3
        or   al,4
        out  0D4h,al
        ret
.f3:    mov  al,7
        out  0Ah,al
        ret
.csr:   mov  dx,[io]                    ; AX = register number -> AX = value
        add  dx,12h
        out  dx,ax
        sub  dx,2
        in   ax,dx
        ret
.wcsr:  mov  dx,[io]                    ; AX = number, CX = value
        add  dx,12h
        out  dx,ax
        sub  dx,2
        mov  ax,cx
        out  dx,ax
        ret

; NE1000/NE2000: collision counter cleared by reading, then the PROM
is_ne:  INB  0
        cmp  al,0FFh
        je   .r
        mov  [old],al
        OUTB 0,61h                      ; page 1, stop
        INB  0Dh
        mov  [old+1],al
        OUTB 0Dh,0FFh
        OUTB 0,20h                      ; page 0
        INB  0Dh
        INB  0Dh
        or   al,al
        jz   .ne
        OUTB 0,[old]
        OUTB 0Dh,[old+1]
        jmp  is_ni50
.r:     ret
.ne:    INB  1Fh                        ; reset
        out  dx,al
        mov  cx,3
        call delay_ms
        OUTB 7,0FFh
        mov  si,.seq
        call regseq
        mov  dx,[io]
        add  dx,10h
        mov  di,prom
        mov  cx,32
.i:     in   al,dx
        stosb
        loop .i
        OUTB 0,21h
        mov  word [nam],n_ne2
        mov  word [tpl],t_ne2
        cmp  word [prom+28],5757h
        jne  .p
        cmp  word [prom+30],5757h
        je   .go
.p:     mov  si,prom                    ; clone without a signature: doubled bytes and a sensible MAC
        mov  cx,6
        xor  bx,bx
.d:     lodsw
        cmp  al,ah
        jne  .n1
        or   bl,al
        loop .d
        or   bl,bl
        jz   is_et16
        test byte [prom],1
        jnz  is_et16
        mov  eax,[prom]                 ; one byte repeated is some other card's register
        cmp  eax,[prom+4]
        jne  .go
        cmp  eax,[prom+8]
        je   is_et16
        jmp  .go
.n1:    cmp  word [prom+14],5757h
        jne  is_et16
        mov  word [nam],n_ne1
        mov  word [tpl],t_ne1
.go:    call irq8390
        jmp  found
.seq    db 0,21h, 0Eh,48h, 0Ah,0, 0Bh,0, 0Fh,0, 7,0FFh, 0Ch,20h, 0Dh,2
        db 0Ah,32, 0Bh,0, 8,0, 9,0, 0,0Ah, 0FFh,0FFh

; Which IRQ does the 8390 at [io] raise? The lines stay masked, only the controller's IRR is read.
; Method 1: empty remote DMA. Method 2: transmission in internal loopback (nothing goes out on the cable).
; CF=1: failed, [irq]=3 (the most common jumper setting)
irq8390:mov  byte [irq],3
        mov  cx,4
.try:   push cx
        cli
        call .quiet
        call irrbase
        push ax
        mov  si,.s1
        test cl,1
        jz   .run
        mov  si,.s2
.run:   call regseq
        mov  cx,3
        call delay_ms
        call irr
        pop  bx
        not  bx
        and  ax,bx
        and  ax,9EB8h                   ; 3,4,5,7,9,10,11,12,15
        push ax
        call .quiet
        mov  si,.s3
        call regseq
        call irrbase                    ; do not leave a latched interrupt behind
        pop  ax
        sti
        pop  cx
        bsf  bx,ax
        jz   .n
        mov  [irq],bl
        clc
        ret
.n:     dec  cx
        jnz  .try
        stc
        ret
.quiet: mov  si,.s0
        jmp  regseq
.s0     db 0,21h, 0Fh,0, 7,0FFh, 0FFh,0FFh
.s1     db 0Ah,0, 0Bh,0, 0Fh,50h, 0,0Ah, 0FFh,0FFh
.s2     db 0Dh,2, 0Ch,20h, 4,40h, 5,60, 6,0, 7,0FFh, 0Fh,0Bh, 0,22h, 0,26h, 0FFh,0FFh
.s3     db 0Dh,0, 0FFh,0FFh
regseq: lodsw                           ; register, value pairs; FFh ends the list
        cmp  al,0FFh
        je   .r
        movzx dx,al
        add  dx,[io]
        mov  al,ah
        out  dx,al
        jmp  regseq
.r:     ret
; IRR after clearing old requests latched on masked lines (call with cli, destroys BX, SI)
irrbase:call irr
        and  ax,9EB8h
        jz   irr
        mov  bx,ax
.l:     bsf  si,bx
        jz   irr
        btr  bx,si
        call .drain
        jmp  .l
.drain: push bx
        push es
        in   al,0A1h
        mov  ah,al
        in   al,21h
        mov  [.mask],ax
        bt   ax,si
        jnc  .d9                        ; unmasked line: it has an owner
        btr  ax,si
        cmp  si,8
        jb   .d1
        and  al,0FBh                    ; cascade
.d1:    mov  cx,ax
        xor  ax,ax
        mov  es,ax
        mov  bx,si
        add  bx,8
        cmp  si,8
        jb   .d2
        add  bx,60h
.d2:    shl  bx,2
        push dword [es:bx]
        mov  word [es:bx],.isr
        mov  [es:bx+2],cs
        mov  al,cl
        out  21h,al
        mov  al,ch
        out  0A1h,al
        sti
        mov  cx,1
        call delay_ms
        cli
        mov  ax,[cs:.mask]
        out  21h,al
        mov  al,ah
        out  0A1h,al
        pop  dword [es:bx]
.d9:    pop  es
        pop  bx
        ret
.isr:   push ax
        mov  ax,[cs:.mask]              ; once is enough, also when the line holds its level
        out  21h,al
        mov  al,ah
        out  0A1h,al
        mov  al,20h
        cmp  si,8
        jb   .i1
        out  0A0h,al
.i1:    out  20h,al
        pop  ax
        iret
.mask   dw 0
irr:    mov  al,0Ah
        out  0A0h,al
        out  20h,al
        in   al,0A0h
        mov  ah,al
        in   al,20h
        push ax
        mov  al,0Bh
        out  0A0h,al
        out  20h,al
        pop  ax
        ret

%include "oldisa.inc"
%include "util.inc"
delay_t equ delay_ms.ticks
%define IOOPT                           ; pcimatch checks for missing ports
%include "pci.inc"
%include "eisa.inc"

%include "nicdb.inc"
m_sig   db 'PKT DRVR'
m_set   db 'SET NIC=',0
m_found db 'Card: $'
m_cmd   db 13,10,'Loading: $'
m_crlf  db 13,10,'$'
m_nodrv db ' - no driver in this version.',13,10,'$'
m_unk   db 'Unknown PCI network card $'
m_noio  db ' - the BIOS assigned no I/O ports.',13,10,'$'
m_noirq db ' - the BIOS assigned no IRQ.',13,10,'$'
m_werr  db 'Cannot write the file.',13,10,'$'
m_usage db 'Usage: NETDET n FILE.BAT | NETDET /c',13,10,'$'
want    db 1
cnt     db 0,0
haspci  db 0
lastbus db 0
multi   db 0
irq     db 0
dma     db 5
dbusy   dw 0
csn     dw 0
ncards  db 0
ldn     db 0
eslot   db 0
reserr  db 0
cardno  db 0
seen    db 0
old     db 0,0
sysbus  db 0
scbst   db 0
align 2
wantbdf dw -1
pcibdf  dw 0
oldcmd  dw 0
newcmd  dw 0
vid     dw 0
did     dw 0
class   dw 0
pciirq  dw 0
io      dw 0
mem     dw 0
tpl     dw 0
nam     dw 0
cmdp    dw 0
rdp     dw 0
npnp    dw 0
pnpios  times 8 dw 0
iomin   dw 0
iomax   dw 0
iostep  dw 0
irqmask dw 0
trig    dw 0
quiet   dw 0
msize   dw 0
idbuf   dd 0
pcisave times 7 dd 0
fname   times 64 db 0
prom    equ $
lblk    equ $+32+((-($-$$+32)) & 7)
outbuf  equ lblk+48
