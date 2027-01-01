; Ladowanie, odswiezanie adresu i usuwanie agenta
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
        mov  cx,6                       ; zaraz za podpisem sterownika jest nasz
        repe cmpsb
        je   present
        cmp  byte [unl],0
        jne  notin
; --- pierwsze ladowanie ---
        call getkey
        jc   nokey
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
        mov  di,ax                      ; DI = adres wektora
        lodsw
        mov  bx,ax                      ; BX = gdzie zapamietac stary
        lodsw                           ; AX = nowa procedura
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

; --- agent juz dziala, ES = jego segment ---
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
        mov  si,hooks                   ; czy nikt nie podpial sie po nas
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
nokey:  mov  dx,m_nokey
        jmp  short fail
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
putip:  mov  cx,4                       ; EAX = adres w kolejnosci sieciowej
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

; DI = 'NAZWA=',0 -> ES:SI = wartosc (CF=1: brak)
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

; DS:DX = nazwa -> plik w fil (zakonczony zerem), CF=1: blad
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

; klucz: 32 cyfry szesnastkowe w KLUCZ.TXT obok programu
getkey: mov  es,[2Ch]
        xor  di,di
        xor  al,al
.z:     mov  cx,-1
        repne scasb
        cmp  [es:di],al
        jne  .z
        lea  si,[di+3]                  ; za podwojnym zerem i licznikiem: pelna nazwa programu
        mov  di,nam
        mov  bx,di
.c:     mov  al,[es:si]
        inc  si
        mov  [di],al
        inc  di
        cmp  al,'\'
        jne  .n
        mov  bx,di
.n:     or   al,al
        jnz  .c
        push cs
        pop  es
        mov  di,bx
        mov  si,m_kfile
        mov  cx,10
        rep  movsb
        mov  dx,nam
        call load
        jc   .r
        mov  si,fil
        mov  di,key
        mov  cx,16
.b:     call hexd
        jc   .r
        mov  ah,al
        shl  ah,4
        call hexd
        jc   .r
        or   al,ah
        stosb
        loop .b
        mov  si,key
        mov  di,key1
        call .dbl
        mov  si,key1
        mov  di,key2
        call .dbl
        clc
.r:     ret
.dbl:   mov  eax,[si]
        mov  ebx,[si+4]
        mov  ecx,[si+8]
        mov  edx,[si+12]
        shl  eax,1
        rcl  ebx,1
        rcl  ecx,1
        rcl  edx,1
        jnc  .nx
        xor  al,87h
.nx:    mov  [di],eax
        mov  [di+4],ebx
        mov  [di+8],ecx
        mov  [di+12],edx
        ret
hexd:   lodsb
        sub  al,'0'
        cmp  al,9
        jbe  .ok
        add  al,'0'
        or   al,20h
        sub  al,'a'
        cmp  al,5
        ja   .bad
        add  al,10
.ok:    clc
        ret
.bad:   stc
        ret

; EAX = adres z wiersza IPADDR pliku konfiguracji mTCP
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
        and  ah,0DFh                    ; duze litery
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

; losowy numer sesji: zegar i licznik przepuszczone przez podpis z kluczem
rnd:    mov  ah,2
        int  1Ah
        mov  [fil],cx
        mov  [fil+2],dx
        mov  ah,4
        int  1Ah
        mov  [fil+4],cx
        mov  [fil+6],dx
        xor  ax,ax
        mov  es,ax
        mov  eax,[es:46Ch]
        mov  [fil+8],eax
        xor  al,al
        out  43h,al
        in   al,40h
        mov  ah,al
        in   al,40h
        mov  [fil+12],ax
        push cs
        pop  es
        mov  si,fil
        mov  cx,14
        call mac
        mov  eax,[tag]
        mov  [session],eax
        ret

; IRQ karty: wektor wskazujacy do bloku pamieci, w ktorym lezy sterownik
findirq:
        mov  ax,[old60]
        shr  ax,4
        add  ax,[old60+2]
        mov  dx,ax                      ; DX = akapit sterownika
        mov  ah,52h
        int  21h
        mov  ax,[es:bx-2]
.m:     mov  es,ax
        inc  ax
        mov  bx,ax                      ; BX..CX = blok
        mov  cx,ax
        add  cx,[es:3]
        cmp  dx,bx
        jb   .same
        cmp  dx,cx
        jb   .got
        cmp  byte [es:0],'M'
        mov  ax,cx
        je   .m
.same:  mov  bx,[old60+2]               ; poza lista blokow (np. UMB): ten sam segment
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
irqvec: xor  bp,bp                      ; AL = IRQ -> DI = adres wektora (0-7: INT 08h, 8-15: INT 70h)
        cmp  al,8
        jb   .lo
        mov  bp,60h*4
.lo:    movzx di,al
        shl  di,2
        lea  di,[di+bp+20h]
        ret
irqs    db 3,4,5,7,10,11,12,15,2,9,14,6,-1

hooks:                                  ; adres wektora, gdzie stary, nowa procedura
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
m_kfile db 'KLUCZ.TXT',0
m_cfg   db 'MTCPCFG=',0
m_tmp   db 'TMP=',0
m_ipad  db 'IPADDR',0
m_ok    db 'Zdalne sterowanie wlaczone: $'
m_port  db ', port UDP 19930.',13,10,'$'
m_noirq db '(Nie znalazlem przerwania karty, odpowiedzi beda wolniejsze.)'
m_crlf  db 13,10,'$'
m_upd   db 'Zdalne sterowanie: nowy adres $'
m_gone  db 'Zdalne sterowanie wylaczone.',13,10,'$'
m_notin db 'Zdalne sterowanie nie jest wlaczone.',13,10,'$'
m_busy  db 'Nie moge sie usunac: inny program rezydentny dziala po mnie.',13,10,'$'
m_nodrv db 'Brak packet drivera pod INT 60h. Wpisz SIEC.',13,10,'$'
m_nokey db 'Brak klucza: plik KLUCZ.TXT obok programu (32 cyfry szesnastkowe).',13,10,'$'
m_noip  db 'Brak adresu IP w pliku z %MTCPCFG%.',13,10,'$'
m_noacc db 'Sterownik nie oddal pakietow IP albo ARP.',13,10,'$'
m_use   db 'PUPPET     wlacza zdalne sterowanie albo odswieza jego adres IP',13,10
        db 'PUPPET /u  wylacza',13,10,'$'
FILMAX  equ 4000
nam     equ $                           ; robocze, tylko przy ladowaniu
fil     equ $+132
