; ORVM assembly   registers: R0..R7   (R0 = return value)
; global data area: 32 bytes
;   PI           offset    4  REAL
;   counter      offset    0  NUM
;   primes       offset   12  NUM[5]

; ---- function square.NUM   frame 8 bytes, 3 instructions, cost 6
square.NUM:
        LD    R0, x                     ; t1 = x * x
        MUL   R0, R0, R0
        RET   R0                        ; return t1

; ---- function square.REAL   frame 16 bytes, 3 instructions, cost 6
square.REAL:
        LD    R0, x                     ; t1 = x * x
        FMUL  R0, R0, R0
        RET   R0                        ; return t1

; ---- function factorial   frame 16 bytes, 11 instructions, cost 23
factorial:
        LD    R0, n                     ; if n > 1 goto L1
        BGT   R0, #1, L1
        LDI   R0, #1                    ; return 1
        RET   R0
L1:
        LD    R0, n                     ; t1 = n - 1
        SUB   R1, R0, #1
        PUSH  R1                        ; param t1
        CALL  factorial                 ; t2 = call factorial, 1
        LD    R1, n                     ; t3 = n * t2
        MUL   R1, R1, R0
        RET   R1                        ; return t3

; ---- function sumArray   frame 32 bytes, 22 instructions, cost 41
sumArray:
        LDI   R0, #0                    ; total = 0
        LDI   R1, #0                    ; i = 0
        LDI   R2, #0                    ; t3 = 0
        ST    i, R1
        ST    t3, R2
        ST    total, R0
L2:
        LD    R0, i                     ; if i >= size goto L4
        LD    R1, size
        BGE   R0, R1, L4
        LD    R0, t3                    ; t2 = arr[t3]
        LDX   R1, arr(R0)
        LD    R2, total                 ; total = total + t2
        ADD   R2, R2, R1
        LD    R3, i                     ; i = i + 1
        INC   R3
        ADD   R0, R0, #4                ; t3 = t3 + 4
        ST    i, R3                     ; goto L2
        ST    t3, R0
        ST    total, R2
        JMP   L2
L4:
        LD    R0, total                 ; return total
        RET   R0

; ---- function bump   frame 0 bytes, 4 instructions, cost 6
bump:
        LD    R0, counter               ; counter = counter + 1
        INC   R0
        ST    counter, R0               ; return
        RET   

; ---- function poly   frame 52 bytes, 10 instructions, cost 17
poly:
        LD    R0, x                     ; t1 = x + y
        LD    R1, y
        ADD   R2, R0, R1
        MUL   R3, R2, R2                ; t3 = t1 * t1
        SUB   R0, R0, R1                ; t4 = x - y
        MUL   R0, R0, R0                ; t6 = t4 * t4
        SUB   R3, R3, R0                ; p = t3 - t6
        SHL   R2, R2, #1                ; q = t1 * 2
        ADD   R3, R3, R2                ; t8 = p + q
        RET   R3                        ; return t8

; ---- function classify   frame 32 bytes, 20 instructions, cost 40
classify:
        LD    R0, a                     ; if a <= b goto L5
        LD    R1, b
        BLE   R0, R1, L5
        LD    R0, a                     ; t5 = a * b
        LD    R1, b
        MUL   R0, R0, R1
        ADD   R2, R0, #1                ; r = t5 + 1
        ST    r, R2                     ; goto L6
        ST    t5, R0
        JMP   L6
L5:
        LD    R0, a                     ; t5 = a * b
        LD    R1, b
        MUL   R0, R0, R1
        SUB   R2, R0, #1                ; r = t5 - 1
        ST    r, R2
        ST    t5, R0
L6:
        LD    R0, r                     ; t4 = r + t5
        LD    R1, t5
        ADD   R0, R0, R1
        RET   R0                        ; return t4

; ---- function loopWork   frame 80 bytes, 28 instructions, cost 54
loopWork:
        LDI   R0, #0                    ; s = 0
        LDI   R1, #0                    ; i = 0
        LD    R2, k                     ; t2 = k * 3
        MUL   R2, R2, #3
        LDI   R3, #0                    ; t6 = 0
        ST    i, R1
        ST    s, R0
        ST    t2, R2
        ST    t6, R3
L7:
        LD    R0, i                     ; if i >= n goto L9
        LD    R1, n
        BGE   R0, R1, L9
        LD    R0, t2                    ; t3 = t2 + i
        LD    R1, i
        ADD   R2, R0, R1
        LD    R3, t6                    ; data[t6] = t3
        STX   data(R3), R2
        LDX   R4, data(R3)              ; t5 = data[t6]
        LD    R5, s                     ; s = s + t5
        ADD   R5, R5, R4
        INC   R1                        ; i = i + 1
        ADD   R3, R3, #4                ; t6 = t6 + 4
        ST    i, R1                     ; goto L7
        ST    s, R5
        ST    t6, R3
        JMP   L7
L9:
        LD    R0, s                     ; return s
        RET   R0

; ---- function grade   frame 4 bytes, 14 instructions, cost 27
grade:
        LD    R0, marks                 ; if marks < 85 goto L10
        BLT   R0, #85, L10
        LDI   R0, #"A"                  ; return "A"
        RET   R0
L10:
        LD    R0, marks                 ; if marks < 70 goto L12
        BLT   R0, #70, L12
        LDI   R0, #"B"                  ; return "B"
        RET   R0
L12:
        LD    R0, marks                 ; if marks < 50 goto L14
        BLT   R0, #50, L14
        LDI   R0, #"C"                  ; return "C"
        RET   R0
L14:
        LDI   R0, #"F"                  ; return "F"
        RET   R0

; ---- function main   frame 284 bytes, 186 instructions, cost 363
main:
        LDI   R0, #0                    ; counter = 0
        LDI   R1, #3.14159              ; PI = 3.14159
        LDI   R2, #2                    ; primes[0] = 2
        ST    primes, R2
        LDI   R2, #3                    ; primes[4] = 3
        ST    primes+4, R2
        LDI   R2, #5                    ; primes[8] = 5
        ST    primes+8, R2
        LDI   R2, #7                    ; primes[12] = 7
        ST    primes+12, R2
        LDI   R2, #11                   ; primes[16] = 11
        ST    primes+16, R2
        OUT   #"Program: "              ; print "Program: "
        OUT   #"Oblion"                 ; print "Oblion"
        OUT   #"  initial: "            ; print "  initial: "
        OUT   #'O'                      ; print 'O'
        OUTLN                           ; println
        OUT   #"age = "                 ; print "age = "
        OUT   #20                       ; print 20
        OUT   #", height = "            ; print ", height = "
        OUT   #5.9                      ; print 5.9
        OUT   #", active = "            ; print ", active = "
        OUT   #TRUE                     ; print TRUE
        OUTLN                           ; println
        OUT   #"c = "                   ; print "c = "
        OUT   #16                       ; print 16
        OUT   #", d = "                 ; print ", d = "
        OUT   #169                      ; print 169
        OUT   #", e = "                 ; print ", e = "
        OUT   #1                        ; print 1
        OUT   #", avg = "               ; print ", avg = "
        OUT   #6.5                      ; print 6.5
        OUTLN                           ; println
        OUT   #"Eligible"               ; print "Eligible"
        OUTLN                           ; println
        OUT   #"a is greater than b and 5"; print "a is greater than b and 5"
        OUTLN                           ; println
        OUT   #"logic works"            ; print "logic works"
        OUTLN                           ; println
        OUT   #"Wednesday"              ; print "Wednesday"
        OUTLN                           ; println
        OUT   #"Good"                   ; print "Good"
        OUTLN                           ; println
        LDI   R2, #0                    ; sum = 0
        LDI   R3, #1                    ; i = 1
        ST    PI, R1
        ST    counter, R0
        ST    i, R3
        ST    sum, R2
L32:
        LD    R0, i                     ; if i > 5 goto L34
        BGT   R0, #5, L34
        LD    R0, sum                   ; sum = sum + i
        LD    R1, i
        ADD   R0, R0, R1
        INC   R1                        ; i = i + 1
        ST    i, R1                     ; goto L32
        ST    sum, R0
        JMP   L32
L34:
        OUT   #"FOR   sum 1..5 = "      ; print "FOR   sum 1..5 = "
        LD    R0, sum                   ; print sum
        OUT   R0
        OUTLN                           ; println
        LDI   R1, #1                    ; n = 1
        ST    n, R1
L35:
        LD    R0, n                     ; if n >= 100 goto L36
        BGE   R0, #100, L36
        LD    R0, n                     ; n = n * 2
        SHL   R0, R0, #1
        ST    n, R0                     ; goto L35
        JMP   L35
L36:
        OUT   #"WHILE first power of 2 >= 100 = "; print "WHILE first power of 2 >= 100 = "
        LD    R0, n                     ; print n
        OUT   R0
        OUTLN                           ; println
        LDI   R1, #0                    ; k = 0
        ST    k, R1
L37:
        LD    R0, k                     ; k = k + 1
        INC   R0
        ST    k, R0                     ; if k == 2 goto L38
        BEQ   R0, #2, L38
        CALL  bump                      ; call bump, 0
L38:
        LD    R0, k                     ; if k < 5 goto L37
        BLT   R0, #5, L37
        OUT   #"DO-WHILE counter = "    ; print "DO-WHILE counter = "
        LD    R0, counter               ; print counter
        OUT   R0
        OUTLN                           ; println
        LDI   R1, #0                    ; j = 0
        LD    R2, PI                    ; t13 = PI * 0.0
        FMUL  R3, R2, #0.0
        LDI   R4, #0                    ; t31 = 0
        ST    j, R1
        ST    t13, R3
        ST    t31, R4
L41:
        LD    R0, j                     ; if j >= 6 goto L43
        BGE   R0, #6, L43
        LD    R0, j                     ; t10 = j * j
        MUL   R1, R0, R0
        CVT   R1, R1, REAL              ; t11 = (REAL) t10
        LD    R2, t13                   ; t14 = t11 + t13
        FADD  R1, R1, R2
        CVT   R1, R1, NUM               ; t15 = (NUM) t14
        LD    R3, t31                   ; scores[t31] = t15
        STX   scores(R3), R1
        INC   R0                        ; j = j + 1
        ADD   R3, R3, #4                ; t31 = t31 + 4
        ST    j, R0                     ; goto L41
        ST    t31, R3
        JMP   L41
L43:
        OUT   #"scores[5] = "           ; print "scores[5] = "
        LD    R0, scores+20             ; t16 = scores[20]
        OUT   R0                        ; print t16
        OUT   #", sum(primes) = "       ; print ", sum(primes) = "
        PUSHA primes                    ; param &primes
        PUSH  #5                        ; param 5
        CALL  sumArray                  ; t17 = call sumArray, 2
        OUT   R0                        ; print t17
        OUTLN                           ; println
        OUT   #"square(7) = "           ; print "square(7) = "
        PUSH  #7                        ; param 7
        CALL  square.NUM                ; t18 = call square.NUM, 1
        OUT   R0                        ; print t18
        OUT   #", square(1.5) = "       ; print ", square(1.5) = "
        PUSH  #1.5                      ; param 1.5
        CALL  square.REAL               ; t19 = call square.REAL, 1
        OUT   R0                        ; print t19
        OUTLN                           ; println
        OUT   #"factorial(6) = "        ; print "factorial(6) = "
        PUSH  #6                        ; param 6
        CALL  factorial                 ; t20 = call factorial, 1
        OUT   R0                        ; print t20
        OUTLN                           ; println
        OUT   #"grade(77) = "           ; print "grade(77) = "
        PUSH  #77                       ; param 77
        CALL  grade                     ; t21 = call grade, 1
        OUT   R0                        ; print t21
        OUTLN                           ; println
        OUT   #"poly(5, 2) = "          ; print "poly(5, 2) = "
        PUSH  #5                        ; param 5
        PUSH  #2                        ; param 2
        CALL  poly                      ; t22 = call poly, 2
        OUT   R0                        ; print t22
        OUT   #", classify(4, 3) = "    ; print ", classify(4, 3) = "
        PUSH  #4                        ; param 4
        PUSH  #3                        ; param 3
        CALL  classify                  ; t23 = call classify, 2
        OUT   R0                        ; print t23
        OUT   #", loopWork(5, 2) = "    ; print ", loopWork(5, 2) = "
        PUSH  #5                        ; param 5
        PUSH  #2                        ; param 2
        CALL  loopWork                  ; t24 = call loopWork, 2
        OUT   R0                        ; print t24
        OUTLN                           ; println
        LDI   R1, #""                   ; line = ""
        LDI   R2, #0                    ; p = 0
        LDI   R3, #0                    ; t32 = 0
        ST    line, R1
        ST    p, R2
        ST    t32, R3
L44:
        LD    R0, p                     ; if p >= 5 goto L46
        BGE   R0, #5, L46
        LD    R0, t32                   ; t26 = primes[t32]
        LDX   R1, primes(R0)
        CVT   R1, R1, TEXT              ; t27 = (TEXT) t26
        LD    R2, line                  ; t28 = concat line, t27
        CAT   R2, R2, R1
        CAT   R2, R2, #" "              ; line = concat t28, " "
        LD    R3, p                     ; p = p + 1
        INC   R3
        ADD   R0, R0, #4                ; t32 = t32 + 4
        ST    line, R2                  ; goto L44
        ST    p, R3
        ST    t32, R0
        JMP   L44
L46:
        OUT   #"primes: "               ; print "primes: "
        LD    R0, line                  ; print line
        OUT   R0
        OUTLN                           ; println
        OUT   #"area of circle r=2: "   ; print "area of circle r=2: "
        PUSH  #2.0                      ; param 2.0
        CALL  square.REAL               ; t29 = call square.REAL, 1
        LD    R1, PI                    ; t30 = PI * t29
        FMUL  R1, R1, R0
        OUT   R1                        ; print t30
        OUTLN                           ; println
        HALT                            ; return
