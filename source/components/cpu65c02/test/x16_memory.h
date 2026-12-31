// *******************************************************************************************
//
//      Name :      f256_memory.h
//      Purpose :   The F256 memory map, for the 65C02 tests.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#pragma once
#include <stdint.h>
#if __has_include("common_module.h")                                                // On the board : the core in internal
#include "common_module.h"                                                          // RAM (KEEPINRAM).
#endif

#define F256_RAM_BANKS   (64)                                                        // 512K
#define F256_ROM_BANKS   (32)

extern uint8_t f256Low[0xA000];
extern uint8_t (*f256BankedRAM)[0x2000];                                             // (Allocated : on the board, PSRAM,
extern uint8_t (*f256ROM)[0x4000];                                                   // as anything over 16K.)
void F256MemoryInitialise(void);
void F256SetBanks(void);
void F256Reset(void);
int F256Execute(int cycles);
void FlatReset(void);
int FlatExecute(int cycles);
uint16_t DormannRun(const uint8_t *image,bool f256);
