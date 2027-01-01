// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_memory.c
//      Purpose :   The F256's memory map, and the CPU in it.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The MMU makes the CPU's eight 8K slots from any of the machine's 160 blocks : 64 of RAM, 64 of flash, and
//      32 of expansion. Each slot has a pointer
//      to where its $0000 would be, so the whole address is added to it. The four sets of eight are the LUTs,
//      and $0000 says which is used.
//
//      The K2 and Jr2 have four times the RAM. Two bits for each slot say which quarter of it a RAM block is in.
//      They are at $0002 (slots 0 to 3, slot 0 lowest) and $0003, for each LUT, and are there when its blocks are.
//
//      Three things aren't in the pointers : the MMU's own registers, which are over the first 16 bytes
//      whatever is there, writes to flash and to the I/O pages, and page 0 of the I/O altogether.
//

#include <string.h>
#include <stdlib.h>
#include "f256_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define BLOCKS          (160)
#define RAM_BLOCKS      (64)                                                        // Without the extensions
#define EXPANSION_BLOCK (128)
#define OTHERS          (4)                                                         // Blocks that depend on the model
#define IO_SLOT         (6)
#define EDITING         (0x80)                                                      // In $0000
#define IO_OFF          (0x04)                                                      // In $0001
#define FLASH_LAST      (0x7F)                                                      // The block that it starts from

static uint8_t *physical;                                                           // RAM, flash, expansion
static uint8_t *nothing;                                                            // What is read where there is nothing
static uint8_t control,ioControl;                                                   // $0000 and $0001
static uint8_t luts[4][8];
static uint8_t extensions[4][2];                                                    // The K2's $0002 and $0003
static struct { int block;uint8_t *first,*second; } others[OTHERS];                 // Flash for each generation. NULL is unused
static bool expansionThere = false,expansionWrite = false;
static uintptr_t readRegion[8],writeRegion[8],fetchRegion[8];                       // 0 : look more closely

static void *_Allocate(size_t size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_aligned_calloc(64,1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

/**
 * @brief      Allocate the memory.
 *
 * @return     false if there isn't enough.
 */
bool F256MemoryInitialise(void) {
    physical = _Allocate(F256_MEMORY_SIZE);nothing = _Allocate(F256_BLOCK);
    if (!physical || !nothing) return false;
    memset(nothing,0xFF,F256_BLOCK);
    memset(physical + F256_FLASH,0xFF,F256_FLASH_SIZE + F256_EXPANSION_SIZE);
    return true;
}

uint8_t *F256Physical(void) { return physical; }

/**
 * @brief      Put something in the flash. That is all that can : a program's writes to it do nothing.
 *
 * @param[in]  block  0 to 63, of 8K
 */
void F256LoadFlash(int block,const uint8_t *data,int size) {
    const int at = block * F256_BLOCK;
    if (at + size > F256_FLASH_SIZE) size = F256_FLASH_SIZE - at;
    if (size <= 0) return;
    for (int i = 0;i < OTHERS;i++) {                                                // It is the same for all of them now.
        if (others[i].first == NULL || others[i].block < block || others[i].block * F256_BLOCK >= at + size) continue;
        free(others[i].first);others[i].first = NULL;
    }
    memcpy(physical + F256_FLASH + at,data,size);
}

/**
 * @brief      Say what the K2 and Jr2 have in a block of the flash instead of what is in it now. A reset changes them.
 *
 * @param[in]  size  At most 8K
 */
void F256LoadSecondFlash(int block,const uint8_t *data,int size) {
    for (int i = 0;i < OTHERS;i++) {
        if (others[i].first != NULL) continue;
        uint8_t *both = _Allocate(F256_BLOCK * 2);
        if (both == NULL) return;
        memcpy(both,physical + F256_FLASH + block * F256_BLOCK,F256_BLOCK);
        memset(both + F256_BLOCK,0xFF,F256_BLOCK);
        memcpy(both + F256_BLOCK,data,size > F256_BLOCK ? F256_BLOCK : size);
        others[i].block = block;others[i].first = both;others[i].second = both + F256_BLOCK;
        return;
    }
}

/**
 * @brief      Set the pointers for a slot, from the LUT in use.
 */
static void KEEPINRAM(_SetSlot)(int slot) {
    const uintptr_t base = slot * F256_BLOCK;
    if (slot == IO_SLOT && (ioControl & IO_OFF) == 0) {
        const uintptr_t page = (uintptr_t)tinyVicky.page[ioControl & 3] - base;
        readRegion[slot] = (ioControl & 3) ? page : 0;
        writeRegion[slot] = 0;fetchRegion[slot] = page;
        return;
    }
    const int block = luts[control & 3][slot];
    const bool isRAM = block < RAM_BLOCKS;
    const bool isExpansion = block >= EXPANSION_BLOCK;
    const bool there = block < BLOCKS && (!isExpansion || expansionThere);
    const int quarter = isRAM ? (extensions[control & 3][slot >> 2] >> ((slot & 3) * 2)) & 3 : 0;
    const uint32_t at = isRAM ? (block + quarter * RAM_BLOCKS) * F256_BLOCK : F256_FLASH + (block - RAM_BLOCKS) * F256_BLOCK;
    readRegion[slot] = fetchRegion[slot] = (uintptr_t)(there ? physical + at : nothing) - base;
    writeRegion[slot] = (isRAM || (isExpansion && there && expansionWrite)) ? readRegion[slot] : 0;
}

static void KEEPINRAM(_SetAll)(void) { for (int i = 0;i < 8;i++) _SetSlot(i); }

/**
 * @brief      What is in the expansion socket.
 *
 * @param[in]  canWrite  It is RAM
 */
void F256SetExpansionWrite(bool canWrite,bool there) { expansionWrite = canWrite;expansionThere = there;_SetAll(); }

/**
 * @brief      The reset button : the first LUT is used, with I/O. What is in the LUTs stays, unless it has been off.
 */
void F256MemoryReset(bool hard) {
    control = ioControl = 0;
    for (int i = 0;i < OTHERS;i++) {
        if (others[i].first != NULL) memcpy(physical + F256_FLASH + others[i].block * F256_BLOCK,f256.second ? others[i].second : others[i].first,F256_BLOCK);
    }
    if (hard || !f256.second) memset(extensions,0,sizeof(extensions));
    if (hard) {
        memset(physical,0,F256_RAM_SIZE_2);
        if (expansionWrite) memset(physical + F256_EXPANSION,0,F256_EXPANSION_SIZE);
        for (int i = 0;i < 4;i++) {
            for (int j = 0;j < 7;j++) luts[i][j] = j;
            luts[i][7] = FLASH_LAST;
        }
    }
    _SetAll();
}

uint8_t F256GetSlot(int lut,int slot) { return luts[lut & 3][slot & 7]; }
uint8_t F256GetExtensions(int lut,int half) { return extensions[lut & 3][half & 1]; }
int F256GetLUT(void) { return control & 3; }

// *******************************************************************************************
//
//                                          The CPU
//
// *******************************************************************************************

#define NOW(left)       (f256.runEnd - (left))                                      // From the cycles left of a run

/**
 * @brief      The first 16 bytes. Those that aren't the MMU's just now are memory.
 */
static uint8_t KEEPINRAM(_ReadMMU)(uint32_t a) {
    if (a == 0) return control;
    if (a == 1) return ioControl;
    if (a >= 8 && (control & EDITING)) return luts[(control >> 4) & 3][a - 8];
    if (a < 4 && f256.second && (control & EDITING)) return extensions[(control >> 4) & 3][a - 2];
    return *(uint8_t *)(readRegion[0] + a);
}

static void KEEPINRAM(_WriteMMU)(uint32_t a,uint8_t d) {
    if (a == 0) {
        const bool other = ((control ^ d) & 3) != 0;
        control = d;
        if (other) _SetAll();
    } else if (a == 1) {
        ioControl = d;_SetSlot(IO_SLOT);
    } else if (a >= 8 && (control & EDITING)) {
        luts[(control >> 4) & 3][a - 8] = d;
        if (((control >> 4) & 3) == (control & 3)) _SetSlot(a - 8);
    } else if (a < 4 && f256.second && (control & EDITING)) {
        extensions[(control >> 4) & 3][a - 2] = d;
        if (((control >> 4) & 3) == (control & 3)) _SetAll();
    } else if (writeRegion[0] != 0) *(uint8_t *)(writeRegion[0] + a) = d;
}

/**
 * @brief      A write to something without a pointer : I/O, or what can't be written.
 */
static void KEEPINRAM(_WriteOther)(uint32_t a,uint8_t d,int left) {
    if ((a >> 13) != IO_SLOT || (ioControl & IO_OFF)) return;
    const int page = ioControl & 3;
    if (page != 0) TVWrite(page,a,d); else F256WriteIO(a,d,NOW(left));
}

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t a,int left) {
    if (__builtin_expect(a < 16,0)) return _ReadMMU(a);
    const uintptr_t p = readRegion[a >> 13];
    if (__builtin_expect(p != 0,1)) return *(uint8_t *)(p + a);
    return F256ReadIO(a,NOW(left));
}

static inline __attribute__((always_inline)) void _Write(uint16_t a,uint8_t d,int left) {
    if (__builtin_expect(a < 16,0)) { _WriteMMU(a,d);return; }
    const uintptr_t p = writeRegion[a >> 13];
    if (__builtin_expect(p != 0,1)) *(uint8_t *)(p + a) = d; else _WriteOther(a,d,left);
}

static inline __attribute__((always_inline)) uint32_t _Fetch16(uint32_t a) {
    const uint8_t *p = (const uint8_t *)(fetchRegion[a >> 13] + a);
    if (__builtin_expect((a & 0x1FFF) != 0x1FFF,1)) return p[0] | (p[1] << 8);      // Both in the same slot
    a = (a + 1) & 0xFFFF;
    return p[0] | (*(uint8_t *)(fetchRegion[a >> 13] + a) << 8);
}

#define C02_READ(a)             _Read(a,0)
#define C02_WRITE(a,d)          _Write(a,d,0)
#define C02_READ_AT(a,left)     _Read(a,left)
#define C02_WRITE_AT(a,d,left)  _Write(a,d,left)
#define C02_FETCH(a)            (*(uint8_t *)(fetchRegion[(a) >> 13] + (a)))
#define C02_FETCH16(a)          _Fetch16(a)
#include "c02_execute.h"
//
//      The 65C816 : the first F256's FPGA doesn't use the bank in its addresses. It is too big for internal
//      RAM, so runs from flash, through the cache.
//
#define C816_READ(a)            _Read(a,0)
#define C816_WRITE(a,d)         _Write(a,d,0)
#define C816_READ_AT(a,left)    _Read(a,left)
#define C816_WRITE_AT(a,d,left) _Write(a,d,left)
#define C816_FETCH(a)           (*(uint8_t *)(fetchRegion[((a) >> 13) & 7] + ((a) & 0xFFFF)))
#pragma push_macro("KEEPINRAM")
#undef KEEPINRAM
#define KEEPINRAM(f)            f
#include "c816_execute.h"
#pragma pop_macro("KEEPINRAM")

// *******************************************************************************************
//
//                                  For the debugger and control.py
//
// *******************************************************************************************

uint8_t F256ReadMemory(uint16_t a) {
    if (a < 16) return _ReadMMU(a);
    const uintptr_t p = readRegion[a >> 13];
    return (p != 0) ? *(uint8_t *)(p + a) : F256PeekIO(a);
}

void F256WriteMemory(uint16_t a,uint8_t d) { _Write(a,d,f256.runEnd - f256.clock); }

//
//      All of it, one after another : the RAM that there is, then the flash and the expansion.
//
uint32_t F256PhysicalSize(void) { return F256_MEMORY_SIZE - (f256.second ? 0 : F256_RAM_SIZE_2 - F256_RAM_SIZE); }

static uint32_t _Place(uint32_t a) { return (!f256.second && a >= F256_RAM_SIZE) ? a + F256_RAM_SIZE_2 - F256_RAM_SIZE : a; }

uint8_t F256ReadPhysical(uint32_t a) {
    a = _Place(a);
    if (a >= F256_MEMORY_SIZE || (a >= F256_EXPANSION && !expansionThere)) return 0xFF;
    return physical[a];
}

void F256WritePhysical(uint32_t a,uint8_t d) {
    a = _Place(a);
    if (a >= F256_MEMORY_SIZE) return;
    physical[a] = d;tinyVicky.changed = true;
}
