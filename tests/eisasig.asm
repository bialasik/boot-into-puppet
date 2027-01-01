; EISASIG - wpisuje podpis 'EISA' pod F000:FFD9, jak w BIOS-ie plyty EISA (tylko QEMU i440FX, tylko do testow)
bits 16
cpu 386
org 100h
        mov  ax,0B10Ah
        xor  bx,bx
        mov  di,58h
        int  1Ah
        push ecx
        or   ecx,3000h                  ; PAM0: F0000-FFFFF do zapisu
        mov  ax,0B10Dh
        int  1Ah
        mov  ax,0F000h
        mov  es,ax
        mov  dword [es:0FFD9h],'EISA'
        pop  ecx
        mov  ax,0B10Dh
        int  1Ah
        ret
