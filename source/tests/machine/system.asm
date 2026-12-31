; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      system.asm
;       Purpose :   Tests the arithmetic, DMA, timers, interrupts, the clock and random numbers.
;       Date :      31st December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
                .include "check.inc"

ticks = $50
frames = $51
lines = $52
DMA = $DF00
PENDING = $D660
MASK = $D66C

Main            write   $DE00,$34,$12,$78,$56, $0A,0,$39,$30, $FF,$FF,$FF,$FF,2,0,0,0
                check   1,$DE10,$60                         ; $1234 * $5678 = $06260060
                check   2,$DE11,$00
                check   3,$DE12,$26
                check   4,$DE13,$06
                check   5,$DE14,<1234                       ; 12345 / 10 = 1234, and 5
                check   6,$DE15,>1234
                check   7,$DE16,5
                check   8,$DE17,0
                check   9,$DE18,1                           ; $FFFFFFFF + 2
                check   10,$DE1B,0
;
;               DMA : fill 300 bytes at $20000, copy 200 of them to $21001, and a rectangle.
;
                write   DMA,$05
                write   DMA+8,0,0,2,0,<300,>300,0
                write   DMA+1,$C3
                jsr     RunDMA
                write   DMA,$01
                write   DMA+4,0,0,2,0,1,$10,2,0,200,0,0
                jsr     RunDMA
                write   DMA,$07                           ; 5 across and 3 down, in lines of 64, at $20800
                write   DMA+8,0,8,2,0,5,0,3,0,0,0,64,0
                write   DMA+1,$11
                jsr     RunDMA
                write   DMA,$03                           ; and copied into lines of 16, at $20C00
                write   DMA+4,0,8,2,0,0,12,2,0,5,0,3,0,64,0,16,0
                jsr     RunDMA
                lda     #$80
                sta     $00
                lda     #$10
                sta     $0D
                check   11,$A000,$C3
                check   12,$A000+299,$C3
                check   13,$A000+300,0
                check   14,$B000,0
                check   15,$B001,$C3
                check   16,$B001+199,$C3
                check   17,$B001+200,0
                check   18,$A804,$11
                check   19,$A805,0
                check   20,$A800+64,$11
                check   21,$A800+128+4,$11
                check   22,$A800+192,0
                check   23,$AC00,$11
                check   24,$AC05,0
                check   25,$AC00+16,$11
                check   26,$AC00+32+4,$11
                check   27,$AC00+48,0
;
;               Timer 0 counts dots, 4 a cycle. It is read 8 cycles after it starts, then 18.
;
                write   $D651,0,0,0
                write   $D654,0,0,0,$80
                ldx     #$0B
                stx     $D650                               ; From 0, and counting (4)
                nop                                         ; 2
                nop                                         ; 2
                lda     $D651                               ; 4
                sta     $40
                stz     $D650
                ldx     #$0B
                stx     $D650
                nop                                         ; 10 cycles more
                nop
                nop
                nop
                nop
                nop
                nop
                lda     $D651
                sec
                sbc     $40
                sta     $41
                check   28,$41,40
;
;               Down from 1000 to 0, then its interrupt is pending, masked or not.
;
                stz     $D650
                lda     #$FF
                sta     PENDING
                sta     PENDING+1
                sta     PENDING+2
                check   29,PENDING,0
                write   $D651,<1000,>1000,0
                write   $D654,0,0,0,0
                lda     #4
                sta     $D650
                check   30,$D651,<1000
                lda     #1
                sta     $D650
                ldx     #100                                ; 5 cycles each : 500, which is 2,000 dots
-               dex
                bne     -
                lda     PENDING
                and     #$10
                sta     $42
                check   31,$42,$10
                lda     #$10                                ; Writing it clears it
                sta     PENDING
                lda     PENDING
                and     #$10
                sta     $42
                check   32,$42,0
;
;               Interrupts : a frame has one SOF, one line interrupt, and 105,000 cycles. Timer 0 is set to every
;               42,000 dots, which is 10 in each frame.
;
                stz     $D650
                lda     #<Interrupt
                sta     $FFFE
                lda     #>Interrupt
                sta     $FFFF
                write   $D654,1,<42000,>42000,0
                write   $D018,1,100,0
                stz     ticks
                stz     frames
                stz     lines
                lda     #$FF
                sta     PENDING
                lda     #<~$13                              ; (A 1 masks it)
                sta     MASK
                lda     #$FF
                sta     MASK+1
                sta     MASK+2
                lda     #2
                sta     $D650
                lda     #9
                sta     $D650
                cli
-               lda     frames
                cmp     #1
                bne     -
                stz     ticks
                stz     lines
-               lda     frames
                cmp     #11
                bne     -
                sei
                check   33,ticks,100
                check   34,lines,10
                check   35,$53,135                          ; The beam's row then, which is from the sync, 35 lines before
                stz     $D018
;
;               Timer 1 counts frames
;
                stz     $D650
                lda     #$FF
                sta     PENDING
                sta     MASK
                write   $D65C,0,3,0,0
                lda     #2
                sta     $D658
                lda     #$89
                sta     $D658
-               lda     PENDING
                and     #$20
                beq     -
                check   36,$D659,3
                stz     $D658
;
;               The clock is set, and then read. It is BCD, 24 hours.
;
                write   $D69E,$0E                         ; Stop it, 24 hours
                lda     #$59
                sta     $D690
                sta     $D692
                lda     #$23
                sta     $D694
                lda     #$06
                sta     $D69E                               ; Going again
                check   37,$D690,$59
                check   38,$D694,$23
;
;               Random numbers from the same seed are the same, and not all alike.
;
                jsr     Seeded
                sta     $44
                lda     $D6A5
                sta     $45
                jsr     Seeded
                eor     $44
                sta     $46
                check   39,$46,0
                lda     $D6A4
                cmp     $44
                bne     +
                lda     $D6A5
                eor     $45
                bne     +
                check   40,$FFFF,0                          ; (It never moves : this fails)
+               check   41,$D6A7,$12                        ; An F256K
;
;               The serial port, joined to itself : its speed, a byte there and back, and the interrupt for one.
;
                write   $D633,$80
                write   $D630,163,0
                check   42,$D630,163
                write   $D633,$03
                write   $D634,$10
                write   $D632,$07
                check   43,$D635,$60
                lda     #$FF
                sta     PENDING+1
                lda     #1
                sta     $D631
                lda     #$5E
                sta     $D630
                check   44,$D635,$61
                lda     PENDING+1
                and     #1
                sta     $47
                check   45,$47,1
                check   46,$D630,$5E
                check   47,$D635,$60
;
;               The pads : none are there, so all their buttons are up, and the clock and port go in order.
;
                write   $D880,$05
                write   $D880,$85
                lda     $D880
                and     #$40
                sta     $48
                check   48,$48,$40
                check   49,$D884,$FF
                check   50,$D885,$0F
                write   $D880,0
                finish

Seeded          write   $D6A4,$34,$12,2
                lda     #1
                sta     $D6A6
                lda     $D6A4
                rts

RunDMA          lda     DMA                                 ; Start it, and wait
                ora     #$80
                sta     DMA
-               lda     DMA+1
                bmi     -
                lda     #0
                sta     DMA
                rts

Interrupt       pha
                lda     PENDING
                and     #$13
                sta     PENDING
                bit     #$10
                beq     +
                inc     ticks
+               bit     #$02
                beq     +
                inc     lines
                pha
                lda     $D01A
                sta     $53
                pla
+               bit     #$01
                beq     +
                inc     frames
+               pla
                rti
