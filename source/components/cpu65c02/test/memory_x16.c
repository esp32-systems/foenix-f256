// *******************************************************************************************
//
//      Name :      memory_f256.c
//      Purpose :   The 65C02 core in the Foenix F256's memory map, with the checks it
//                  needs : writes to $00 and $01 select the RAM and ROM banks, $9F00-$9FFF
//                  is I/O, $A000-$BFFF banked RAM, $C000-$FFFF banked ROM (not written).
//                  Reads through a table of 256 byte pages (I/O pages null) ; writes test
//                  $00/$01, then a table (ROM pages to a sink, I/O pages null).
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#define C02Reset    F256Reset
#define C02Execute  F256Execute

#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "f256_memory.h"

uint8_t *f256Read[256],*f256Write[256];                                               // Each page, or NULL : I/O
uint8_t *f256Fetch[256];                                                             // Instruction bytes : never I/O (the
static uint8_t ioFetch[256];                                                        // F256 doesn't run code there), so no
                                                                                    // test. Its I/O page is this.
uint8_t f256Low[0xA000];                                                             // $0000-$9FFF
uint8_t (*f256BankedRAM)[0x2000];                                                    // $A000-$BFFF
uint8_t (*f256ROM)[0x4000];                                                          // $C000-$FFFF
static uint8_t sink[256];                                                           // ROM writes go here.
uint8_t f256IOLast;                                                                  // (The I/O, stood in for.)

uint8_t F256IORead(uint16_t a) {
    return f256IOLast ^ (a & 0xFF);
}

void F256IOWrite(uint16_t a,uint8_t d) {
    f256IOLast = d;
}

void F256SetBanks(void) {
    uint8_t *ram = f256BankedRAM[f256Low[0] % F256_RAM_BANKS];
    uint8_t *rom = f256ROM[f256Low[1] % F256_ROM_BANKS];
    for (int p = 0;p < 0x20;p++) f256Read[0xA0 + p] = f256Write[0xA0 + p] = f256Fetch[0xA0 + p] = ram + p * 256;
    for (int p = 0;p < 0x40;p++) { f256Read[0xC0 + p] = f256Fetch[0xC0 + p] = rom + p * 256;f256Write[0xC0 + p] = sink; }
}

void F256MemoryInitialise(void) {
    if (f256BankedRAM == NULL) f256BankedRAM = calloc(F256_RAM_BANKS,0x2000);
    if (f256ROM == NULL) f256ROM = calloc(F256_ROM_BANKS,0x4000);
    for (int p = 0;p < 0xA0;p++) f256Read[p] = f256Write[p] = f256Fetch[p] = f256Low + p * 256;
    f256Read[0x9F] = f256Write[0x9F] = NULL;f256Fetch[0x9F] = ioFetch;
    F256SetBanks();
}

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t a) {
    uint8_t *p = f256Read[a >> 8];
    if (__builtin_expect(p != NULL,1)) return p[a & 0xFF];
    return F256IORead(a);
}

static inline __attribute__((always_inline)) void _Write(uint16_t a,uint8_t d) {
    if (__builtin_expect(a < 2,0)) { f256Low[a] = d;F256SetBanks();return; }
    uint8_t *p = f256Write[a >> 8];
    if (__builtin_expect(p != NULL,1)) p[a & 0xFF] = d; else F256IOWrite(a,d);
}

#define C02_READ(a)         _Read(a)
#define C02_FETCH(a)        (f256Fetch[(a) >> 8][(a) & 0xFF])
#define C02_WRITE(a,d)      _Write(a,d)
#include "c02_execute.h"
