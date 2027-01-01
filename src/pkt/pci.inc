; pci.inc - PCI BIOS (czesc nierezydentna). [pcibdf] = bus/dev/fn
pci_rd8:  mov ax,0B108h
          jmp short pci_call
pci_rd16: mov ax,0B109h
          jmp short pci_call
pci_rd32: mov ax,0B10Ah
          jmp short pci_call
pci_wr8:  mov ax,0B10Bh
          jmp short pci_call
pci_wr16: mov ax,0B10Ch
          jmp short pci_call
pci_wr32: mov ax,0B10Dh
pci_call: push bx                       ; DI = rejestr, (E)CX = dane
        push di
        mov  bx,[pcibdf]
        int  1Ah
        pop  di
        pop  bx
        ret
pci_check:
        mov  ax,0B101h
        int  1Ah
        jc   .no
        cmp  edx,20494350h
        jne  .no
        or   ah,ah
        jnz  .no
        clc
        ret
.no:    stc
        ret
; Szuka karty nr [cardno] z tablicy pcitab (dw vendor,device,flagi,nazwa; 0 konczy). BX = wpis.
pci_find:
        mov  bx,pcitab
        mov  byte [seen],0
.e:     mov  dx,[bx]
        or   dx,dx
        jz   .no
        xor  si,si
.i:     mov  dx,[bx]
        mov  cx,[bx+2]
        push bx
        push si
        mov  ax,0B102h
        int  1Ah
        mov  dx,bx
        pop  si
        pop  bx
        jc   .nx
        or   ah,ah
        jnz  .nx
        cmp  word [wantbdf],-1          ; /d: dokladnie ta karta
        je   .cnt
        cmp  dx,[wantbdf]
        je   .hit
        inc  si
        jmp  .i
.cnt:   mov  al,[seen]
        inc  byte [seen]
        cmp  al,[cardno]
        je   .hit
        inc  si
        jmp  .i
.nx:    add  bx,8
        jmp  .e
.hit:   mov  [pcibdf],dx
        clc
        ret
.no:    stc
        ret
; Wybudza karte (D0), wlacza I/O i bus mastering niezaleznie od BIOS-u; ustawia [io] i [irq].
pci_setup:
        mov  di,10h
        mov  si,pcisave
.s:     call pci_rd32
        mov  [si],ecx
        add  si,4
        add  di,4
        cmp  di,28h
        jb   .s
        mov  di,0Ch
        call pci_rd32
        mov  [si],ecx
        mov  di,3Ch
        call pci_rd8
        mov  [irq],cl
        mov  di,06h
        call pci_rd16
        test cl,10h
        jz   .d0
        mov  di,34h
        call pci_rd8
        mov  byte [seen],16
.cap:   and  cx,0FCh
        jz   .d0
        mov  di,cx
        call pci_rd16
        cmp  cl,1
        je   .pm
        mov  cl,ch
        dec  byte [seen]
        jnz  .cap
        jmp  .d0
.pm:    add  di,4
        call pci_rd16
        test cl,3
        jz   .d0
        and  cx,0FEFCh                  ; D0, bez PME
        or   ch,80h
        call pci_wr16
        mov  cx,20
        call delay_ms
        mov  di,10h                     ; przejscie D3->D0 kasuje konfiguracje
        mov  si,pcisave
.r:     mov  ecx,[si]
        call pci_wr32
        add  si,4
        add  di,4
        cmp  di,28h
        jb   .r
        mov  di,0Ch
        mov  ecx,[si]
        call pci_wr32
        mov  di,3Ch
        mov  cl,[irq]
        call pci_wr8
.d0:    mov  di,04h
        call pci_rd16
        mov  [oldcmd],cx
%ifndef PCICMD
%define PCICMD 5                         ; I/O + bus master
%endif
        or   cx,PCICMD
        call pci_wr16
        call pci_rd16
        mov  [newcmd],cx
        mov  di,0Dh
        call pci_rd8
        cmp  cl,32
        jae  .lat
        mov  cl,32
        call pci_wr8
.lat:
%ifdef IOBAR
        mov  eax,[pcisave+IOBAR*4]
        test al,1
        jz   .noio
%else                                   ; detektor: pierwszy zakres I/O karty
        mov  si,pcisave
.bar:   lodsd
        test al,1
        jnz  .iob
        cmp  si,pcisave+24
        jb   .bar
%ifdef IOOPT                            ; porty nie sa konieczne
        xor  ax,ax
        jmp  .ioset
%endif
        jmp  .noio
.iob:
%endif
        and  ax,0FFFCh
%ifndef IOOPT
        jz   .noio
%endif
.ioset: mov  [io],ax
        mov  al,[irq]
        dec  al
        cmp  al,15                      ; dozwolone 1..15
        jae  .noirq
        clc
        ret
.noio:  mov  dx,m_noio
        stc
        ret
.noirq: mov  dx,m_noirq
        stc
        ret
