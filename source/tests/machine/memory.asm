; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      memory.asm
;       Purpose :   Tests the MMU, and the I/O pages.
;       Date :      31st December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
                .include "check.inc"

LUT = $08

Main            check   1,$0000,$00                         ; It starts with LUT 0, and page 0 of the I/O
                check   2,$0001,$00

                lda     #$80                                ; Edit LUT 0, while it is used : it starts as 0 to 6,
                sta     $00                                 ; but for the last, which -test makes RAM
                check   3,LUT+0,0
                check   4,LUT+6,6
                lda     #$10                                ; Slot 5 is block 16
                sta     LUT+5
                lda     #$5A
                sta     $A123
                lda     #$11                                ; and then 17
                sta     LUT+5
                lda     #$A5
                sta     $A123
                check   5,$A123,$A5
                lda     #$10
                sta     LUT+5
                check   6,$A123,$5A
                lda     #$10
                sta     LUT+4                               ; The same block in two slots
                lda     #$77
                sta     $8123
                check   7,$A123,$77
;
;               Not being edited, $08 to $0F are memory.
;
                stz     $00
                lda     #$3C
                sta     LUT+2
                check   8,LUT+2,$3C
                lda     #$80
                sta     $00
                check   9,LUT+2,2
;
;               Another LUT is edited, and then used. It has the same code and stack as this.
;
                lda     #$A0                                ; Edit 2, use 0
                sta     $00
                ldx     #7
-               txa
                sta     LUT,x
                dex
                bpl     -
                lda     #$20
                sta     LUT+5
                check   10,$A123,$77                        ; (It isn't used yet)
                lda     #$A2
                sta     $00
                lda     #$21
                sta     $A123
                check   11,LUT+5,$20
                lda     #$80
                sta     $00
                check   12,$A123,$77
                lda     #$20
                sta     LUT+5
                check   13,$A123,$21
;
;               The I/O pages, and the memory under them.
;
                lda     #2
                sta     $01
                lda     #$41
                sta     $C000
                inc     $01
                lda     #$F2
                sta     $C000
                check   14,$C000,$F2
                dec     $01
                check   15,$C000,$41
                lda     #4                                  ; I/O off : it is block 6
                sta     $01
                lda     #$99
                sta     $C000
                check   16,$C000,$99
                lda     #$80
                sta     $00
                lda     #6
                sta     LUT+5
                check   17,$A000,$99
                stz     $01
;
;               Flash can't be written, and there is nothing in the expansion socket.
;
                lda     #$41
                sta     LUT+5
                lda     $A000
                sta     $40
                eor     #$FF
                sta     $A000
                lda     $A000
                eor     $40
                sta     $41
                check   18,$41,0
                lda     #$80
                sta     LUT+5
                stz     $A000
                check   19,$A000,$FF
;
;               An instruction that crosses from one slot to the next, which isn't the block after it.
;
                lda     #$12
                sta     LUT+4
                lda     #$18
                sta     LUT+5
                lda     #$A9                                ; LDA #$6E, and RTS
                sta     $9FFF
                lda     #$6E
                sta     $A000
                lda     #$60
                sta     $A001
                jsr     $9FFF
                sta     $42
                check   20,$42,$6E
                finish
