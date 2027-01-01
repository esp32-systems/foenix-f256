// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_dma.c
//      Purpose :   The DMA, at $DF00, which fills and copies memory.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It works in the vertical blank, with the CPU stopped, and a large one takes more than one of them :
//      about 45K is copied in each, or 136K filled. Programs watch for it not being busy, or the interrupt.
//

#include <string.h>
#include "f256_local.h"

#define ENABLE          (0x01)                                                      // In the control register
#define TWO_WAYS        (0x02)
#define FILL            (0x04)
#define INTERRUPTS      (0x08)
#define START           (0x80)
#define BUSY            (0x80)                                                      // In the status

#define COPY_RATE       (16)                                                        // Bytes in 3 cycles, or 6 of a 2x core's
#define FILL_RATE       (48)

static uint8_t registers[32];
static bool busy = false;
static uint32_t from,to,count;                                                      // What is left of this line of it
static uint32_t width,lines;                                                        // of 'width', and then this many more

static uint32_t _Get(int reg,int size) {
    uint32_t n = 0;
    while (size-- > 0) n = (n << 8) | registers[reg + size];
    return n;
}

void F256DMAReset(void) { memset(registers,0,sizeof(registers));busy = false; }
bool KEEPINRAM(F256DMAWaiting)(void) { return busy; }
uint8_t F256DMARead(int reg) { return (reg == 1) ? (busy ? BUSY : 0) : registers[reg & 31]; }

/**
 * @brief      Write a register. The start bit going on starts it.
 */
void F256DMAWrite(int reg,uint8_t data) {
    const bool starts = reg == 0 && (data & ~registers[0] & START) != 0 && (data & ENABLE) != 0;
    registers[reg & 31] = data;
    if (!starts || busy) return;
    from = _Get(4,3);to = _Get(8,3);
    if (data & TWO_WAYS) { width = _Get(12,2);lines = _Get(14,2); } else { width = _Get(12,3) & (f256.second ? F256_RAM_SIZE_2 - 1 : F256_RAM_SIZE - 1);lines = 1; }
    count = width;
    busy = true;
    F256StopCPU();                                                                  // If this is the blank, it goes at once.
}

/**
 * @brief      Do some of it.
 *
 * @param[in]  cycles  How long it has
 *
 * @return     How long it took.
 */
int F256DMARun(int cycles) {
    uint8_t *ram = F256Physical();
    const uint32_t mask = (f256.second ? F256_RAM_SIZE_2 : F256_RAM_SIZE) - 1;
    const int time = 3 << f256.fast;
    const uint8_t control = registers[0];
    const int rate = (control & FILL) ? FILL_RATE : COPY_RATE;
    int most = cycles * rate / time;
    while (most > 0 && lines > 0 && width > 0) {
        const uint32_t n = ((int)count < most) ? count : (uint32_t)most;
        for (uint32_t i = 0;i < n;i++) {
            ram[to++ & mask] = (control & FILL) ? registers[1] : ram[from & mask];
            from++;
        }
        most -= n;count -= n;
        if (count == 0) {                                                           // The strides are from line to line.
            lines--;count = width;
            if (control & TWO_WAYS) { from += _Get(16,2) - width;to += _Get(18,2) - width; }
        }
    }
    tinyVicky.changed = true;
    if (lines == 0 || width == 0) {
        busy = false;
        if (control & INTERRUPTS) F256Interrupt(F256_INT_DMA);
    }
    return cycles - ((most > 0) ? most * time / rate : 0);
}
