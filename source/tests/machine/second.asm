; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      second.asm
;       Purpose :   Tests what the F256K2 and Jr2 add : 2MB, the second flash, and the clock.
;       Date :      1st January 2027
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       $0002 and $0003 have two bits for each slot, which are bits 6 and 7 of a RAM block's number. Each 8K of the
;       2MB, but for the first two that this is in, is given its number, and then all are looked at.
;
                .include "check.inc"

LUT = $08
block = $40                                                 ; 2 to 255
wrong = $41

Main            stz     $01
                check   1,$D6A7,ID
                lda     #$80                                ; Edit LUT 0, and use it
                sta     $00
                stz     $02
                stz     $03
                lda     #2                                  ; All but the first two
                sta     block
-               jsr     Select
                lda     block
                sta     $A000
                sta     $BFFF
                inc     block
                bne     -
                lda     #2
                sta     block
                stz     wrong
-               jsr     Select
                lda     block
                eor     $A000
                ora     wrong
                sta     wrong
                lda     block
                eor     $BFFF
                ora     wrong
                sta     wrong
                inc     block
                bne     -
                check   2,wrong,0

                lda     #$C5                                ; The other slots have their own bits.
                sta     block
                jsr     Select
                check   3,$03,%00001100
                stz     $02
                lda     #%00110000                          ; Slot 2 is in $4000, so bits 4 and 5 of $0002
                sta     $02
                lda     #$05
                sta     LUT+2
                check   4,$4000,$C5
                stz     $02
                check   5,$4000,$05
                lda     #$7F                                ; They do nothing to the flash's blocks.
                sta     LUT+5
                lda     $A000
                sta     wrong
                stz     $03
                lda     $A000
                eor     wrong
                sta     wrong
                check   6,wrong,0

                lda     #$90                                ; Each LUT has its own. LUT 1, while 0 is used
                sta     $00
                lda     #$FF
                sta     $02
                check   7,$4000,$05
                lda     #$80
                sta     $00
                check   8,$02,0
                stz     $00                                 ; And when none is being changed, those are memory.
                lda     #$5A
                sta     $02
                check   9,$0002,$5A
                lda     #$80
                sta     $00
                check   10,$02,0
;
;       DMA from $18A000 to $05E000, and back to $1FE000.
;
                stz     $00
                #write  $DF04,$00,$A0,$18,0,$00,$E0,$05,0,$00,$20,$00
                jsr     Copy
                lda     #$80
                sta     $00
                lda     #$2F
                sta     LUT+2
                check   11,$4000,$C5
                check   12,$5FFF,$C5
                stz     $00
                #write  $DF04,$00,$E0,$05,0,$00,$E0,$1F,0,$00,$20,$00
                jsr     Copy
                lda     #$80
                sta     $00
                lda     #$FF
                sta     block
                jsr     Select
                check   13,$A000,$C5
                check   14,$BFFF,$C5
;
;       The second flash : 300 bytes of it.
;
                check   15,$DD60,$40                        ; Nothing is queued.
                #write  $DD61,3,<300,>300,0,0,0
                lda     #1
                sta     $DD60
                check   16,$DD62,<300
                check   17,$DD63,>300
                ldx     #0
-               lda     $DD68
                inx
                bne     -
                check   18,$DD62,300-256
                ldx     #300-256
-               lda     $DD68
                dex
                bne     -
                stz     $DD60
                check   19,$DD60,$40
;
;       Timer 0 counts 25.175MHz, whatever the CPU has : 1,290 cycles are 2,580 dots, at twice the speed.
;
                stz     $D650
                lda     #2
                sta     $D650
                lda     #9
                sta     $D650
                ldx     #0
-               dex
                bne     -                                   ; 2 + 256 * 5 - 1
                stz     $D650                               ; The write is the last of four.
                lda     $D652
                sta     wrong
                check   20,wrong,>((1281+4)*DOTS)
                check   21,$D651,<((1281+4)*DOTS)
                finish

Select          lda     block                               ; The block, in slot 5
                and     #$3F
                sta     LUT+5
                lda     block
                rol     a
                rol     a
                rol     a
                and     #3
                asl     a
                asl     a
                sta     $03
                rts

Copy            lda     #$81
                sta     $DF00
-               lda     $DF01
                bmi     -
                stz     $DF00
                rts
