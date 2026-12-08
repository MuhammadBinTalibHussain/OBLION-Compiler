; ORVM assembly   registers: R0..R7   (R0 = return value)
; global data area: 0 bytes

; ---- function get   frame 20 bytes, 4 instructions, cost 7
get:
        LD    R0, i                     ; t1 = i * 4
        SHL   R0, R0, #2
        LDX   R0, v(R0)                 ; t2 = v[t1]
        RET   R0                        ; return t2

; ---- function main   frame 24 bytes, 26 instructions, cost 49
main:
        LDI   R0, #10                   ; data[0] = 10
        ST    data, R0
        LDI   R0, #20                   ; data[4] = 20
        ST    data+4, R0
        LDI   R0, #30                   ; data[8] = 30
        ST    data+8, R0
        LDI   R0, #40                   ; data[12] = 40
        ST    data+12, R0
        LDI   R0, #0                    ; i = 0
        ST    i, R0
L1:
        LD    R0, i                     ; if i > 4 goto L2
        BGT   R0, #4, L2
        OUT   #"data["                  ; print "data["
        LD    R0, i                     ; print i
        OUT   R0
        OUT   #"] = "                   ; print "] = "
        PUSHA data                      ; param &data
        PUSH  R0                        ; param i
        CALL  get                       ; t1 = call get, 2
        OUT   R0                        ; print t1
        OUTLN                           ; println
        LD    R1, i                     ; i = i + 1
        INC   R1
        ST    i, R1                     ; goto L1
        JMP   L1
L2:
        HALT                            ; return
