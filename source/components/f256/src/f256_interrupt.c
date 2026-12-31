// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_interrupt.c
//      Purpose :   The interrupt controller, at $D660.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Three groups of eight. What asks is remembered as pending until a 1 is written to its bit, whether
//      it is masked or not. A source is either a moment (a frame, a timer), or a line that stays on until
//      its device has been seen to (a 6522). With its edge bit off, one of those is pending again at once.
//

#include <string.h>
#include "f256_local.h"

#define GROUPS          (3)

static uint8_t pending[GROUPS],polarity[GROUPS],edge[GROUPS],mask[GROUPS],level[GROUPS];

static void KEEPINRAM(_Update)(void) {
    F256SetIRQ(((pending[0] & ~mask[0]) | (pending[1] & ~mask[1]) | (pending[2] & ~mask[2])) != 0);
}

void F256InterruptReset(void) {
    memset(pending,0,GROUPS);memset(polarity,0,GROUPS);memset(edge,0,GROUPS);
    memset(mask,0xFF,GROUPS);memset(level,0,GROUPS);
    _Update();
}

/**
 * @brief      Read a register.
 *
 * @param[in]  reg   0 to 15 : pending, polarity, edge and mask, 4 apart
 */
uint8_t KEEPINRAM(F256InterruptRead)(int reg) {
    const uint8_t *all[4] = { pending,polarity,edge,mask };
    return ((reg & 3) < GROUPS) ? all[(reg >> 2) & 3][reg & 3] : 0;
}

void KEEPINRAM(F256InterruptWrite)(int reg,uint8_t data) {
    const int g = reg & 3;
    if (g == GROUPS) return;
    switch ((reg >> 2) & 3) {
        case 0: pending[g] = (pending[g] & ~data) | (level[g] & ~edge[g]);break;
        case 1: polarity[g] = data;break;
        case 2: edge[g] = data;break;
        case 3: mask[g] = data;break;
    }
    _Update();
}

/**
 * @brief      Something has happened.
 *
 * @param[in]  source  F256_INT_xxx
 */
void KEEPINRAM(F256Interrupt)(int source) { pending[source >> 3] |= 1 << (source & 7);_Update(); }

/**
 * @brief      A device's line is on or off.
 */
void KEEPINRAM(F256InterruptLevel)(int source,bool on) {
    const uint8_t bit = 1 << (source & 7);
    uint8_t *l = &level[source >> 3];
    if (((*l & bit) != 0) == on) return;
    *l ^= bit;
    if (on) F256Interrupt(source);
}

/**
 * @brief      The 6522s have their own timers, so look at them. (The first F256 only has one.)
 */
void KEEPINRAM(F256UpdateInterrupts)(uint64_t now) {
    F256InterruptLevel(F256_INT_VIA0,VIAInterrupt(&f256.via0,now));
    if (f256.model == F256_K) F256InterruptLevel(F256_INT_VIA1,VIAInterrupt(&f256.via1,now));
    F256TimerUpdate(now);
    F256ClockUpdate(now);
}

/**
 * @brief      How long until something may interrupt that isn't at the start of a line.
 *
 * @return     Cycles, at least 1
 */
uint32_t KEEPINRAM(F256NextInterrupt)(uint64_t now) {
    uint32_t next = F256TimerNext(now),n = F256ClockNext(now);
    if (n < next) next = n;
    for (int i = 0;i < 2;i++) {
        VIA *v = i ? &f256.via1 : &f256.via0;
        if ((v->ier & 0x7F) == 0) continue;
        n = VIACyclesToInterrupt(v,now);
        if (n != 0 && n < next) next = n;
    }
    return (next == 0) ? 1 : next;
}
