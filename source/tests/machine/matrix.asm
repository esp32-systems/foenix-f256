; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      matrix.asm
;       Purpose :   Reads the keyboard from each side, for ever.
;       Date :      31st December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       It never ends. f256test.py holds keys, and looks at $0200 : port A for each column that is on, the ninth
;       of them on the first 6522, then for each row port B, and then the first 6522's bit 7 (and 1s).
;
                .include "check.inc"

Main            sei
                stz     $01
Scan            lda     #$FF                                ; Columns out, as Match It
                sta     $DB02
                stz     $DB03
                ldx     #0
                lda     #$FE
-               sta     $DB00
                ldy     $DB01
                pha
                tya
                sta     $0200,x
                pla
                sec
                rol     a
                inx
                cpx     #8
                bne     -
                lda     #$FF                                ; The ninth
                sta     $DB00
                lda     #$80
                sta     $DC02
                stz     $DC00
                lda     $DB01
                sta     $0208
                stz     $DC02
                stz     $DB02                               ; Rows out, as the kernel
                lda     #$FF
                sta     $DB03
                ldx     #0
                lda     #$7F
-               sta     $DB01
                ldy     $DB00
                pha
                tya
                sta     $0209,x
                lda     $DC00
                ora     #$7F
                sta     $0211,x
                pla
                sec
                ror     a
                inx
                cpx     #8
                bne     -
                jmp     Scan
