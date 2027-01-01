; DRVFIX - repairs two bugs of the Crynwr packet drivers in memory, right after they are loaded. No parameters.
; 1. 3C503, 3C523, DEPCA, NI5010 and others: the "popf" helper patches its caller through DS, but while a packet
;    is being sent DS belongs to the application, so the driver overwrites the application's data (seen as damaged
;    downloads). The helper is entered with PUSHF / PUSH CS / CALL on the stack, so a plain IRET does the whole job.
; 2. 3C505: the interrupt handler sends a command through the same variables as the code it interrupted. A frame that
;    arrives while another is being sent makes the driver wait forever. The handler now saves these variables; the
;    extra code sits in the command line area of the driver's PSP, which nobody uses any more.
        cpu  386
        org  100h
        cld
        mov  bl,60h                     ; packet drivers live on interrupts 60h..80h
.v:     xor  ax,ax
        mov  es,ax
        movzx di,bl
        shl  di,2
        les  di,[es:di]
        add  di,3
        mov  si,sign
        mov  cx,9
        repe cmpsb
        jne  .next
        xor  di,di                      ; look through the driver's segment
        mov  cx,4000h
.s:     mov  al,80h
        repne scasb
        jne  .b
        cmp  byte [es:di],3Eh           ; cmp byte [is_286],0 / je / push bp / mov bp,sp / push bx
        jne  .s
        cmp  word [es:di+3],7400h
        jne  .s
        cmp  dword [es:di+6],53EC8B55h
        jne  .s
        cmp  dword [es:di+10],83025E8Bh ; mov bx,[bp+2] / add word [bx-2],..
        jne  .s
        cmp  word [es:di+14],0FE47h
        jne  .s
        mov  byte [es:di-1],0CFh        ; IRET
        jmp  .s
.b:     xor  di,di
        mov  cx,4000h
.t:     mov  al,0A3h                    ; mov [rbufct],ax / mov ax,10 / mov si,crecv / call outpcb / ret
        repne scasb
        jne  .next
        cmp  word [es:di+2],0AB8h
        jne  .t
        cmp  word [es:di+4],0BE00h
        jne  .t
        cmp  byte [es:di+8],0E8h
        jne  .t
        cmp  byte [es:di+11],0C3h
        jne  .t
        lea  bp,[di+11]
        add  bp,[es:di+9]               ; outpcb: mov [pcblen],ax / mov [pcbaddr],si
        cmp  word [es:bp],0A32Eh        ; (both with a CS prefix)
        jne  .t
        cmp  word [es:bp+5],3689h
        jne  .t
        mov  ax,[es:bp+2]
        mov  [stub.a],ax
        mov  [stub.d],ax
        mov  ax,[es:bp+7]
        mov  [stub.b],ax
        mov  [stub.c],ax
        lea  ax,[bp-(80h+stub.call-stub)]
        mov  [stub.call-2],ax
        mov  ax,80h-11
        sub  ax,di
        mov  [es:di+9],ax
        mov  si,stub
        mov  di,80h
        mov  cx,stub.end-stub
        rep  movsb
.next:  inc  bl
        cmp  bl,80h
        jbe  .v
        mov  ax,4C00h
        int  21h
stub:   push word [cs:1234h]
.a      equ  $-2
        push word [cs:1234h]
.b      equ  $-2
        call near $+1234h
.call:  pop  word [cs:1234h]
.c      equ  $-2
        pop  word [cs:1234h]
.d      equ  $-2
        ret
.end:
sign    db 'PKT DRVR',0
