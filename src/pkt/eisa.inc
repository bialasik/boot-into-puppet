; eisa.inc - wykrywanie kart EISA. Identyfikator gniazda n: 4 bajty pod nC80h.
; CF=0, gdy plyta ma szyne EISA: podpis w BIOS-ie i identyfikator plyty glownej pod 0C80h
eisa_check:
        push es
        mov  ax,0F000h
        mov  es,ax
        cmp  dword [es:0FFD9h],'EISA'
        pop  es
        jne  .no
        mov  dx,0C80h
        in   al,dx
        cmp  al,0FFh
        je   .no
        test al,80h
        jnz  .no
        clc
        ret
.no:    stc
        ret
; BX = numer gniazda -> AX = producent, DX = produkt (bajty zamienione jak w rejestrach 3Com), CF=1: puste
eisa_id:mov  dx,bx
        shl  dx,12
        add  dx,0C80h
        in   ax,dx
        cmp  ax,-1
        je   .no
        push ax
        add  dx,2
        in   ax,dx
        mov  dx,ax
        pop  ax
        clc
        ret
.no:    stc
        ret
