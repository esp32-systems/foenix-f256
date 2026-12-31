// *******************************************************************************************
//
//      Name :      dormann.c
//      Purpose :   Runs one of Klaus Dormann's tests (a 64K image, started at $0400) on the
//                  65C02 core, in flat memory or the F256's map, until it traps : on its
//                  success address if it passed. For the PC harness and the board's test.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#include <string.h>
#include <stdbool.h>
#include "cpu65c02.h"
#include "f256_memory.h"

extern uint8_t flatMemory[0x10000];

static uint8_t _Peek(bool f256,uint16_t a) {
    if (!f256) return flatMemory[a];
    if (a < 0xA000) return f256Low[a];
    if (a < 0xC000) return f256BankedRAM[f256Low[0] % F256_RAM_BANKS][a - 0xA000];
    return f256ROM[f256Low[1] % F256_ROM_BANKS][a - 0xC000];
}

//
//      A trap : JMP to itself, or a branch to itself.
//
static bool _IsTrap(bool f256,uint16_t pc) {
    uint8_t op = _Peek(f256,pc);
    if (op == 0x4C) return (_Peek(f256,pc + 1) | (_Peek(f256,pc + 2) << 8)) == pc;
    if ((op & 0x1F) == 0x10 || op == 0x80) return _Peek(f256,pc + 1) == 0xFE;
    return false;
}

/**
 * @brief      Run a test.
 *
 * @param      image    Its 64K
 * @param[in]  f256      In the F256's memory map (else flat)
 *
 * @return     The address it trapped at (its success address if it passed). c02.totalCycles
 *             is the cycles it took.
 */
uint16_t DormannRun(const uint8_t *image,bool f256) {
    if (f256) {
        F256MemoryInitialise();
        memcpy(f256Low,image,0xA000);
        f256Low[0] = f256Low[1] = 0;                                                  // (Banks 0)
        memcpy(f256BankedRAM[0],image + 0xA000,0x2000);
        memcpy(f256ROM[0],image + 0xC000,0x4000);
        F256SetBanks();
        F256Reset();
    } else {
        memcpy(flatMemory,image,0x10000);
        FlatReset();
    }
    c02.pc = 0x0400;                                                                // The tests start here.
    while (c02.totalCycles < 2000000000ull) {                                       // (Not for ever.)
        if (f256) F256Execute(10000); else FlatExecute(10000);
        if (_IsTrap(f256,c02.pc)) {                                                  // A trap if it stays there.
            uint16_t pc = c02.pc;
            if (f256) F256Execute(1); else FlatExecute(1);
            if (c02.pc == pc) break;
        }
    }
    return c02.pc;
}
