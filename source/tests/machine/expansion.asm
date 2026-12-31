; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      expansion.asm
;       Purpose :   Tests the RAM in the expansion socket : each of its 32 blocks is different.
;       Date :      31st December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
                .include "check.inc"

LUT = $08

Main            lda     #$80
                sta     $00
                ldx     #$9F                                ; Its number in each, from the last
-               stx     LUT+5
                stx     $A000
                stx     $BFFF
                dex
                bmi     -
                ldx     #$80
                stz     $40
-               stx     LUT+5
                txa
                eor     $A000
                ora     $40
                sta     $40
                txa
                eor     $BFFF
                ora     $40
                sta     $40
                inx
                cpx     #$A0
                bne     -
                check   1,$40,0
                lda     #$A0                                ; and nothing after them
                sta     LUT+5
                stz     $A000
                check   2,$A000,$FF
                finish
