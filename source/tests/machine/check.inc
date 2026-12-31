; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      check.inc
;       Purpose :   What the machine's test programs share.
;       Date :      31st December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       f256test.py assembles each, runs it with -test, and reads what it left at $7E00 :
;
;               0       how many checks were done
;               1       how many weren't what they should be
;               2-      for each of those (30 at most), its number, what it was, and what it should be
;
;       'check n,address,value' is a check, whose number is given in the comment beside it. The program ends with
;       'finish'. $00F0 to $00F7 are used.
;
                .cpu    "w65c02"
results = $7E00
number = $F0
wanted = $F1
got = $F2

check           .macro                                      ; Its number, where it is, what it should be
                lda     \2
                ldx     #\1
                ldy     #\3
                jsr     Compare
                .endm

check24         .macro                                      ; The same, of three bytes
                check   \1,\2,<(\3)
                check   \1,\2+1,>(\3)
                check   \1,\2+2,`(\3)
                .endm

finish          .macro
                stp
                .endm

                * = $1000
                sei
                ldx     #$FF
                txs
                stz     results
                stz     results+1
                jmp     Main

Compare         stx     number
                sty     wanted
                sta     got
                inc     results
                cmp     wanted
                beq     _Right
                lda     results+1
                inc     results+1
                cmp     #30
                bcs     _Right
                sta     $F3
                asl     a
                adc     $F3
                tax
                lda     number
                sta     results+2,x
                lda     got
                sta     results+3,x
                lda     wanted
                sta     results+4,x
_Right          rts

WriteBytes                                                  ; After the JSR : an address, how many, and those bytes
                pla
                sta     $F4
                pla
                sta     $F5
                ldy     #1
                lda     ($F4),y
                sta     $F6
                iny
                lda     ($F4),y
                sta     $F7
                iny
                lda     ($F4),y
                sta     $F3
                clc                                         ; To the first of them
                lda     $F4
                adc     #4
                sta     $F4
                bcc     +
                inc     $F5
+               ldy     #0
-               lda     ($F4),y
                sta     ($F6),y
                iny
                cpy     $F3
                bne     -
                tya
                clc
                adc     $F4
                sta     $F4
                bcc     +
                inc     $F5
+               jmp     ($F4)

write           .macro                                      ; An address, and the bytes to put there
                jsr     WriteBytes
                .word   [\@][0]
                .byte   _to-_from
_from           .byte   [\@][1:]
_to
                .endm
