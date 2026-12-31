; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      scene.asm
;       Purpose :   Sets up the I/O from a list that f256test.py puts after it, and waits.
;       Date :      31st December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Each entry is an I/O page, an address, a length, and that many bytes. The last has $FF as its page.
;
                .cpu    "w65c02"
from = $F0
to = $F2
left = $F4

                * = $1000
                sei
                ldx     #$FF
                txs
                lda     #<List
                sta     from
                lda     #>List
                sta     from+1
_Next           jsr     Get
                cmp     #$FF
                beq     _Done
                sta     $01
                jsr     Get
                sta     to
                jsr     Get
                sta     to+1
                jsr     Get
                sta     left
                jsr     Get
                sta     left+1
_Copy           lda     left
                ora     left+1
                beq     _Next
                jsr     Get
                sta     (to)
                inc     to
                bne     +
                inc     to+1
+               lda     left
                bne     +
                dec     left+1
+               dec     left
                bra     _Copy
_Done           bra     _Done

Get             lda     (from)
                inc     from
                bne     +
                inc     from+1
+               rts
List
