// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_timer.c
//      Purpose :   The two 24 bit timers, at $D650 and $D658.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The first counts the video's dots, four for each of the CPU's cycles, and the second counts frames.
//      It isn't said exactly when one that starts again does so : here, one that counts up to n and is then
//      cleared interrupts every n.
//

#include <string.h>
#include "f256_local.h"

#define ENABLE          (0x01)                                                      // In the control register
#define CLEAR           (0x02)
#define LOAD            (0x04)
#define UP              (0x08)
#define INTERRUPTS      (0x80)                                                      // The second timer needs this
#define THEN_CLEAR      (0x01)                                                      // In the compare's control register
#define THEN_LOAD       (0x02)
#define DOTS            (4 >> f256.fast)                                            // A cycle
#define MASK            (0xFFFFFF)

typedef struct {
    uint8_t control,compareControl;
    uint32_t value,load,compare;
    uint8_t written[3];                                                             // The value to load, as it is given
} TIMER;

static TIMER timers[2];
static uint64_t last = 0;                                                           // When the first was brought up to date

/**
 * @brief      How many counts until it is at its target. If it is there now, that is all the way round.
 */
static inline uint32_t _Until(const TIMER *t) {
    const uint32_t n = ((t->control & UP) ? t->compare - t->value : t->value - t->compare) & MASK;
    return (n == 0) ? MASK + 1 : n;
}

/**
 * @brief      Move one on.
 */
static void KEEPINRAM(_Count)(int which,uint32_t counts) {
    TIMER *t = &timers[which];
    if ((t->control & ENABLE) == 0) return;
    while (counts != 0) {
        const uint32_t until = _Until(t);
        if (counts < until) { t->value = (t->value + ((t->control & UP) ? counts : -counts)) & MASK;return; }
        counts -= until;
        t->value = t->compare;
        if (which == 0 || (t->control & INTERRUPTS)) F256Interrupt(which ? F256_INT_TIMER1 : F256_INT_TIMER0);
        if (t->compareControl & THEN_CLEAR) t->value = 0;
        else if (t->compareControl & THEN_LOAD) t->value = t->load;
        if (t->value == t->compare && (t->compareControl & 3)) return;              // It is stuck there.
    }
}

void KEEPINRAM(F256TimerUpdate)(uint64_t now) {
    if (now <= last) return;
    const uint64_t cycles = now - last;
    last = now;
    _Count(0,cycles > MASK / DOTS ? MASK : (uint32_t)cycles * DOTS);
}

void F256TimerFrame(void) { _Count(1,1); }

/**
 * @brief      How long until the first one interrupts.
 */
uint32_t KEEPINRAM(F256TimerNext)(uint64_t now) {
    if ((timers[0].control & ENABLE) == 0) return 0xFFFFFFFF;
    return (_Until(&timers[0]) + DOTS - 1) / DOTS;
}

void F256TimerReset(uint64_t now) { memset(timers,0,sizeof(timers));last = now; }

/**
 * @brief      Read a register, 0 to 15 for both timers.
 */
uint8_t F256TimerRead(int reg,uint64_t now) {
    const TIMER *t = &timers[reg >> 3];
    F256TimerUpdate(now);
    reg &= 7;
    if (reg == 0) return t->value == t->compare;
    if (reg < 4) return t->value >> ((reg - 1) * 8);
    if (reg == 4) return t->compareControl;
    return t->compare >> ((reg - 5) * 8);
}

void F256TimerWrite(int reg,uint8_t data,uint64_t now) {
    TIMER *t = &timers[reg >> 3];
    F256TimerUpdate(now);
    reg &= 7;
    if (reg == 0) {
        t->control = data;
        if (data & LOAD) t->value = t->load;
        if (data & CLEAR) t->value = 0;
    } else if (reg < 4) {
        t->written[reg - 1] = data;
        t->load = t->written[0] | (t->written[1] << 8) | ((uint32_t)t->written[2] << 16);
    } else if (reg == 4) t->compareControl = data;
    else {
        const int shift = (reg - 5) * 8;
        t->compare = (t->compare & ~(0xFFu << shift)) | ((uint32_t)data << shift);
    }
    F256StopCPU();                                                                  // It may be due sooner than the end of this run.
}
