bits 16
org 100h
mov cx,[dev]
mov dx,10B7h
xor si,si
mov ax,0B102h
int 1Ah
mov di,4
mov ax,0B109h
int 1Ah
and cx,0FFFAh
mov ax,0B10Ch
int 1Ah
ret
dev dw 9055h
