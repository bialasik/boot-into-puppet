; oldisa.inc - probes for less common ISA cards (included by netdet.asm).
; Each is_xxx gets the address in [io] and ends with "jmp found" or a plain return.
; Read-only signatures come first; anything that writes to ports runs after the popular cards.

; compare CX ports from [io]+BX with the bytes at SI; ZF=1 when equal, read only
sig:    mov  dx,[io]
        add  dx,bx
.l:     in   al,dx
        cmp  al,[si]
        jne  .r
        inc  si
        inc  dx
        loop .l
        cmp  al,al
.r:     ret
s_hp    db 08h,00h,09h
s_il    db 02h,07h,01h                  ; Interlan
s_ilok  db 00h,55h
s_att   db 08h,00h,6Ah
s_507   db '*3CO'
s_dec   db 0FFh,00h,55h,0AAh,0FFh,00h,55h,0AAh

; raise an interrupt with [trig], read which masked line went up, clean up with [quiet] -> [irq], CF=1: none
irqtest:cli
        call irrbase
        push ax
        call [trig]
        mov  cx,3
        call delay_ms
        call irr
        pop  bx
        not  bx
        and  ax,bx
        and  ax,9EB8h
        push ax
        call [quiet]
        call irrbase
        pop  ax
        sti
        bsf  bx,ax
        jz   .n
        mov  [irq],bl
        clc
        ret
.n:     stc
        ret

; ES:DI = RAM? ZF=1 yes; the contents are preserved
isram:  push word [es:di]
        mov  word [es:di],5AA5h
        in   al,61h
        cmp  word [es:di],5AA5h
        jne  .n
        mov  word [es:di],0A55Ah
        in   al,61h
        cmp  word [es:di],0A55Ah
.n:     pop  word [es:di]
        ret

; first empty 16 KB below E000h -> [mem]
freeseg:mov  si,.mems
.l:     lodsw
        mov  [mem],ax
        cmp  ax,0D001h
        je   .r
        push es
        mov  es,ax
        xor  di,di
        mov  cx,2000h
        mov  ax,-1
        repe scasw
        pop  es
        jne  .l
.r:     ret
.mems   dw 0D000h,0D800h,0D400h,0CC00h,0C800h,0D001h

; Zenith Z-Note: "NETIDBLK" in the BIOS, read only
is_znote:
        push es
        mov  ax,0F000h
        mov  es,ax
        xor  di,di
        mov  cx,0FFF0h
.l:     mov  al,'N'
        repne scasb
        jne  .r
        cmp  dword [es:di],'ETID'
        jne  .l
        cmp  dword [es:di+3],'DBLK'
        jne  .l
        pop  es
        mov  word [tpl],t_znote
        mov  word [nam],n_znote
        jmp  found
.r:     pop  es
        ret

; HP PC LAN: HP address in the PROM and a board number; the IRQ is set by software
is_hp:  xor  bx,bx
        mov  si,s_hp
        mov  cx,3
        call sig
        jne  .r
        INB  0Eh
        cmp  al,57h                     ; a LANCE card by HP
        je   .r
        INB  7
        mov  [old],al
        and  al,6Ch
        jnz  .r
        mov  word [irqmask],2B8h
        cmp  byte [old],91h             ; 27247B also has 10 and 11
        jne  .n
        mov  word [irqmask],0EB8h
.n:     call pickirq
        jnc  .go
        mov  byte [irq],3
.go:    mov  word [tpl],t_hp
        mov  word [nam],n_hp
        jmp  found
.r:     ret

; HP PC LAN Adapter Plus: identification register 4850h, 530xh
is_hpp: mov  dx,[io]
        in   ax,dx
        cmp  ax,4850h
        jne  .r
        inc  dx
        inc  dx
        in   ax,dx
        and  ax,0FFF0h
        cmp  ax,5300h
        jne  .r
        mov  word [tpl],t_hpp
        mov  word [nam],n_hpp
        jmp  found
.r:     ret

; Racal-Interlan NI5210 and NI6510, AT&T StarLAN/EN100: address in the PROM, read only
is_il:  xor  bx,bx
        mov  si,s_il
        mov  cx,3
        call sig
        jne  .n1
        mov  bl,6
        mov  si,s_ilok
        mov  cx,2
        call sig
        jne  .r
        mov  byte [sysbus],1        
        call i586
        mov  word [tpl],t_ni52
        mov  word [nam],n_ni52
        jmp  found
.n1:    mov  bl,8
        mov  si,s_il
        mov  cx,3
        call sig
        jne  .n2
        mov  bl,0Eh
        mov  si,s_ilok
        mov  cx,2
        call sig
        jne  .r
        INB  5                          ; configuration register
        shr  al,2
        and  ax,3
        mov  bx,ax
        mov  al,[bx+.irqs]
        mov  [irq],al
        mov  word [tpl],t_ni65
        mov  word [nam],n_ni65
        jmp  found
.n2:    xor  bx,bx
        mov  si,s_att
        mov  cx,3
        call sig
        jne  .r
        INB  7                          ; bit 2 = 16-bit board
        shr  al,2
        not  al
        and  al,1
        mov  [sysbus],al
        call i586
        mov  word [tpl],t_att
        mov  word [nam],n_att
        jmp  found
.r:     ret
.irqs   db 9,12,15,5

; 82586 card with reset at [io]+0 and channel attention at [io]+1: find its memory and IRQ.
; The chip gets an empty control block at the top of its memory; when it clears "busy" we have both.
i586:   mov  byte [irq],5
        mov  word [trig],.go
        mov  word [quiet],.stop
        push es
        mov  word [mem],0C800h
.seg:   mov  es,[mem]
        mov  word [msize],2000h
.size:  mov  di,[msize]                 ; 0 = 64 KB
        sub  di,10
        call isram
        jne  .next
        xor  ax,ax
        mov  al,[sysbus]
        mov  [es:di],ax                 ; SCP at FFFFF6h
        mov  word [es:di+2],0
        mov  word [es:di+4],0
        mov  dword [es:di+6],0FFFFEEh
        mov  word [es:di-8],1           ; ISCP: busy, SCB offset, SCB base
        mov  word [es:di-6],0
        mov  ax,[msize]
        neg  ax
        mov  [es:di-4],ax
        mov  word [es:di-2],0FFh
        mov  cx,8
        push di
        xor  di,di
        xor  ax,ax
        rep  stosw                      ; SCB
        pop  di
        push di
        call irqtest
        pop  di
        cmp  byte [es:di-8],0
        jne  .big
        test byte [scbst],0F0h          ; "ready" written at the very start: this is where the memory begins
        jnz  .ok
.big:
        mov  ax,[msize]
        or   ax,ax
        jz   .next
        add  ax,ax
        mov  [msize],ax
        jmp  .size
.next:  add  word [mem],200h
        cmp  word [mem],0E000h
        jb   .seg
        mov  word [mem],0D000h          ; not found: the driver's default
.ok:    pop  es
        ret
.go:    OUTB 0,0                        ; reset
        mov  cx,1
        call delay_ms
        OUTB 5,0                        ; NI5210: interrupts on
        OUTB 1,0
        ret
.stop:  mov  al,[es:1]
        mov  [scbst],al
        mov  word [es:2],0A000h         ; acknowledge
        OUTB 1,0
        mov  cx,1
        call delay_ms
        OUTB 0,0
        ret

; DEC DEPCA, DE100, DE200..DE202: signature in the address PROM behind [io]+0Ch
is_depca:
        INB  0
        mov  [old],al
        INB  0Ch
        in   al,dx
        cmp  al,8                       ; the old DEPCA needs its address counter enabled
        jne  .s
        mov  al,[old]
        or   al,8
        mov  dx,[io]
        out  dx,al
        add  dx,0Ch
.s:     mov  cx,40
.s0:    xor  bx,bx
.l:     in   al,dx
        cmp  al,[bx+s_dec]
        je   .m
        xor  bx,bx
        cmp  al,0FFh
        jne  .x
.m:     inc  bx
        cmp  bl,8
        je   .ok
.x:     loop .l
        OUTB 0,[old]
.r:     ret
.ok:    xor  ax,ax                      ; stop the LANCE
        mov  cx,4
        call .wcsr
        mov  si,.m64
        mov  di,0C000h                  ; the top 16 KB give way to the boot ROM when shadow RAM is off
        test byte [old],20h
        jz   .f
        mov  si,.m32
        mov  di,4000h
.f:     push es
        mov  word [msize],0
.fl:    lodsw
        or   ax,ax
        jz   .none
        mov  [mem],ax
        mov  es,ax
        call .ramon
        call isram
        jne  .fl
        push di
        xor  di,di
        call isram
        pop  di
        jne  .fl
        cmp  word [msize],0
        jne  .k
        mov  [msize],es                 ; the first RAM in a possible place
.k:     mov  al,[old]
        and  al,3Bh
        mov  dx,[io]
        out  dx,al
        call isram
        je   .fl
        jmp  .irq
.none:  mov  ax,[msize]                 ; the old DEPCA has no switch
        mov  [mem],ax
        or   ax,ax
        jnz  .irq
        call freeseg                    ; only the 2 KB window, which the driver places itself
.irq:   pop  es
        mov  word [trig],.go
        mov  word [quiet],.stop
        mov  byte [irq],5
        call irqtest
        mov  word [tpl],t_depca
        mov  word [nam],n_depca
        jmp  found
.ramon: mov  al,[old]
        and  al,3Bh
        or   al,80h
        mov  dx,[io]
        out  dx,al
        ret
.go:    mov  al,[old]                   ; initialisation from card memory: the contents do not matter, we never start the rings
        and  al,3Bh
        or   al,82h
        mov  dx,[io]
        out  dx,al
        mov  ax,1
        xor  cx,cx
        call .wcsr
        mov  ax,2
        call .wcsr
        mov  ax,3
        mov  cx,2
        call .wcsr
        xor  ax,ax
        mov  cx,41h
        jmp  .wcsr
.stop:  xor  ax,ax
        mov  cx,7F04h
        call .wcsr
        OUTB 0,[old]
        ret
.wcsr:  mov  dx,[io]                    ; AX = number, CX = value
        add  dx,6
        out  dx,ax
        dec  dx
        dec  dx
        mov  ax,cx
        out  dx,ax
        ret
.m32    dw 0D800h,0E800h,0C800h,0
.m64    dw 0D000h,0E000h,0C000h,0

; Fujitsu MB86965 (Allied Telesis AT1700 and others): constant register bits, its own address, then the EEPROM
is_at17:mov  si,.regs
.g:     lodsw
        or   al,al
        jz   .a
        movzx dx,al
        add  dx,[io]
        in   al,dx
        test al,ah
        jnz  .r
        jmp  .g
.a:     INB  13h
        mov  [old],al
        and  ax,7
        mov  bx,ax
        add  bx,bx
        mov  ax,[bx+l_at17]
        cmp  ax,[io]
        jne  .r
        mov  bl,4
        call .ee
        or   ax,ax
        jnz  .fj
        mov  bl,5
        call .ee
        cmp  ah,4Bh
        je   .icl
        cmp  ah,0F4h
        jne  .fj
        mov  word [tpl],t_at17
        mov  word [nam],n_at17
        jmp  found
.icl:   mov  dx,n_et16i
        jmp  nodrv
.fj:    xor  bl,bl                      ; the same test as in the DK86965 driver
        call .ee
        cmp  ah,[old]
        jne  .r
        mov  si,ax                      ; an EEPROM with 16 equal words is a floating bus, not an EEPROM
        mov  bl,15
.fl:    push bx
        call .ee
        pop  bx
        cmp  ax,si
        jne  .dk
        dec  bl
        jnz  .fl
        ret
.dk:
        mov  word [tpl],t_dk65
        mov  word [nam],n_dk65
        jmp  found
.r:     ret
.regs   db 2,71h, 4,08h, 5,80h, 7,10h, 0
.ee:    movzx bx,bl                     ; BL = word number -> AX
        or   bx,180h
        shl  bx,6
        mov  cx,10
.o:     OUTB 10h,20h
        shl  bx,1
        sbb  al,al
        and  al,80h
        inc  dx
        out  dx,al
        dec  dx
        mov  al,60h
        out  dx,al
        loop .o
        OUTB 11h,80h
        mov  cx,16
.i:     OUTB 10h,20h
        mov  al,60h
        out  dx,al
        inc  dx
        in   al,dx
        shl  al,1
        rcl  bx,1
        loop .i
        OUTB 10h,20h
        mov  al,40h
        out  dx,al
        xor  al,al
        out  dx,al
        mov  ax,bx
        ret

; Racal-Interlan NI5010: called where there is no usable 8390. Address and signature behind a pointer register
is_ni50:cmp  word [io],320h             ; 330h is usually the MIDI port
        je   .r
        mov  di,prom
        xor  cx,cx
.l:     mov  dx,[io]
        add  dx,10h
        mov  ax,cx
        out  dx,ax
        add  dx,6
        in   al,dx
        stosb
        inc  cx
        cmp  cl,9
        jb   .l
        cmp  word [prom],0702h
        jne  .r
        cmp  word [prom+6],5500h
        jne  .r
        cmp  byte [prom+8],0AAh
        jne  .r
        mov  word [trig],.go
        mov  word [quiet],.stop
        mov  byte [irq],3
        call irqtest
        mov  word [tpl],t_ni50
        mov  word [nam],n_ni50
        jmp  found
.r:     ret
.go:    mov  si,.seq                    ; transmission in loopback
        jmp  regseq
.stop:  mov  si,.off
        jmp  regseq
.seq    db 6,0, 17h,0, 1,0, 3,0, 0,0FFh, 2,0FFh, 4,0Ch, 5,1, 10h,0C0h, 11h,07h, 1,0AFh, 12h,21h, 0FFh,0FFh
.off    db 1,0, 3,0, 0,0FFh, 2,0FFh, 17h,0, 0FFh,0FFh

; ICL EtherTeam16: an 8390 without the NE2000 PROM; its data port is at [io]+400h
is_et16:mov  dx,[io]
        add  dx,402h
        mov  al,80h                     ; ROM off, no IRQ, BNC/TP
        out  dx,al
        mov  si,.seq
        call regseq
        mov  dx,[io]
        add  dx,400h
        mov  di,prom
        mov  cx,16
.i:     in   ax,dx
        stosb
        loop .i
        OUTB 0,21h
        cmp  word [prom],0
        jne  .r
        cmp  byte [prom+2],4Bh
        jne  .r
        mov  word [irqmask],9220h       ; software selected: 5, 9, 12, 15
        call pickirq
        jnc  .go
        mov  byte [irq],5
.go:    mov  word [tpl],t_et16
        mov  word [nam],n_et16
        jmp  found
.r:     jmp  is_ni50
.seq    db 0,21h, 0Eh,49h, 0Ah,32, 0Bh,0, 8,0, 9,80h, 0,0Ah, 0FFh,0FFh

; 3Com 3C501: address PROM behind a pointer register
is_3c501:
        mov  di,prom
        xor  cx,cx
.l:     mov  dx,[io]
        add  dx,8
        mov  ax,cx
        out  dx,ax
        add  dx,4
        in   al,dx
        stosb
        inc  cx
        cmp  cl,6
        jb   .l
        mov  eax,[prom]
        and  eax,0FFFFFFh
        cmp  eax,8C6002h
        je   .y
        cmp  eax,0C88000h               ; Sager NP943
        jne  .r
.y:     mov  word [trig],.go
        mov  word [quiet],.stop
        mov  byte [irq],3
        call irqtest
        jnc  .k
        mov  word [trig],.go2
        call irqtest
.k:     mov  word [tpl],t_3c501
        mov  word [nam],n_3c501
        jmp  found
.r:     ret
.go:    INB  6
        INB  7
        OUTB 0Eh,4Dh                    ; the line is driven only when enabled: letting it go raises it
        OUTB 0Eh,0
        ret
.go2:   mov  si,.loop                   ; or send a frame to itself, nothing goes out on the cable
        jmp  regseq
.loop   db 0Eh,80h, 0Eh,0, 8,0C0h, 9,7, 7,0Fh, 0Eh,4Dh, 0FFh,0FFh
.stop:  OUTB 0Eh,80h
        OUTB 0Eh,0
        ret

; 3Com 3C507: the card answers after a sequence on port 100h
id507:  mov  dx,100h
        xor  al,al
        out  dx,al
        mov  cx,255
        mov  al,0FFh
.l:     out  dx,al
        shl  al,1
        jnc  .n
        xor  al,0E7h
.n:     loop .l
        xor  al,al
        out  dx,al
        ret
is_3c507:
        xor  bx,bx
        mov  si,s_507
        mov  cx,4
        call sig
        jne  .r
        mov  word [tpl],t_3c507
        mov  word [nam],n_3c507
        jmp  found
.r:     ret

; 3Com 3C505: a status bit follows a control bit, then the card must answer "give me your address"
is_3c505:
        INB  2
        cmp  al,0FFh
        je   .r
        and  al,10h
        mov  bl,al
        mov  cx,2
.t:     xor  bl,10h
        OUTB 6,bl
        push cx
        mov  cx,60
.w:     push cx
        mov  cx,5
        call delay_ms
        pop  cx
        INB  2
        xor  al,bl
        test al,10h
        jz   .k
        loop .w
        pop  cx
        jmp  .no
.k:     pop  cx
        loop .t
        mov  word [trig],.go
        mov  word [quiet],.stop
        mov  byte [old],2
.try:   mov  byte [irq],3
        call irqtest
        cmp  word [prom],0633h
        jne  .rst
        cmp  word [prom+2],6002h
        je   .hit
.rst:   dec  byte [old]
        jz   .no
        OUTB 6,0C0h                     ; earlier probes may have confused it: hard reset, then its self-test
        mov  cx,50
        call delay_ms
        OUTB 6,0
        mov  cx,50
        call delay_ms
        mov  cx,1000
.rw:    INB  2
        and  al,3
        cmp  al,3
        jne  .try
        push cx
        mov  cx,20
        call delay_ms
        pop  cx
        loop .rw
        jmp  .no
.hit:
        mov  word [tpl],t_3c505
        mov  word [nam],n_3c505
        jmp  found
.no:    OUTB 6,0
.r:     ret
.go:    mov  word [prom],0
        OUTB 6,4                        ; interrupt on the card's answer
        OUTB 0,3                        ; command 3, no parameters
        mov  ah,40h
        call .wait
        OUTB 0,0
        mov  ah,40h
        call .wait
        OUTB 6,7                        ; end of command, its length
        OUTB 0,2
        mov  ah,1
        call .wait
        OUTB 6,4
        mov  ah,20h                     ; the answer is coming
.wait:  mov  cx,500
.wl:    INB  2
        test al,ah
        jnz  .wr
        push cx
        push ax
        mov  cx,1
        call delay_ms
        pop  ax
        pop  cx
        loop .wl
.wr:    ret
.stop:  mov  di,prom
        mov  bx,16
.sl:    mov  ah,20h
        call .wait
        test al,20h
        jz   .se
        mov  ah,al
        INB  0
        stosb
        and  ah,3
        cmp  ah,3                       ; that was the length: the end
        je   .se
        dec  bx
        jnz  .sl
.se:    OUTB 6,1                        ; accepted
        mov  cx,1
        call delay_ms
        OUTB 6,0
        ret

; ======================= Micro Channel =======================
; CF=0: this is an MCA machine; the cards are configured by the BIOS, the drivers read the rest themselves
scan_mca:
        push es
        mov  ah,0C0h
        stc
        int  15h
        jc   .no
        or   ah,ah
        jnz  .no
        test byte [es:bx+5],2
        jz   .no
        pop  es
        mov  cx,8                       ; slots
.s:     mov  al,cl
        add  al,7
        cli
        out  96h,al
        mov  dx,101h
        in   al,dx
        mov  ah,al
        dec  dx
        in   al,dx
        mov  bx,ax
        xor  al,al
        out  96h,al
        sti
        mov  si,mcatab
.t:     lodsw
        or   ax,ax
        jz   .n
        cmp  ax,bx
        je   .h
        add  si,4
        jmp  .t
.h:     lodsw
        mov  [tpl],ax
        mov  dx,[si]
        mov  [nam],dx
        push cx
        or   ax,ax
        jz   .nd
        call found
        jmp  .p
.nd:    call nodrv
.p:     pop  cx
.n:     loop .s
        clc
        ret
.no:    pop  es
        stc
        ret
