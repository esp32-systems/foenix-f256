// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sn76489.c
//      Purpose :   The SN76489 sound generator.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From Texas Instruments' data sheet. Three square waves and a noise, each with 15 volumes 2dB apart,
//      and off. After the genesis project's, which is Sega's version : this is TI's, whose noise comes from 15
//      bits (the bottom two of them), and whose tone of 0 is 1024. The F256's is in its FPGA, and it isn't
//      said which it is like.
//

#include <string.h>
#include "common_module.h"
#include "sn76489_module.h"

#define NOISE           (3)
#define NOISE_START     (0x4000)

static const uint16_t levels[16] = { 4095,3253,2584,2052,1630,1295,1029,817,649,516,410,325,258,205,163,0 };

void PSGReset(PSG *p) {
    memset(p,0,sizeof(PSG));
    memset(p->volume,15,sizeof(p->volume));
    p->noise = NOISE_START;
}

/**
 * @brief      Its one register. With bit 7 on it says what is being set.
 */
void PSGWrite(PSG *p,uint8_t d) {
    if (d & 0x80) p->latched = (d >> 4) & 7;
    const int c = p->latched >> 1;
    if (p->latched & 1) p->volume[c] = d & 15;
    else if (c == NOISE) { p->control = d & 7;p->noise = NOISE_START; }
    else if (d & 0x80) p->tone[c] = (p->tone[c] & 0x3F0) | (d & 15);
    else p->tone[c] = (p->tone[c] & 15) | ((d & 0x3F) << 4);
}

static inline int _Period(const PSG *p,int c) {
    if (c == NOISE && (p->control & 3) < 3) return 16 << (p->control & 3);
    const int n = p->tone[(c == NOISE) ? 2 : c];
    return (n == 0) ? 1024 : n;
}

/**
 * @brief      Make some.
 *
 * @param[in]  steps  How many, at least 1
 *
 * @return     Their average
 */
int KEEPINRAM(PSGMake)(PSG *p,int steps) {
    if ((p->volume[0] & p->volume[1] & p->volume[2] & p->volume[3]) == 15) return 0; // Nobody will know where it was.
    int all = 0;
    for (int c = 0;c < 4;c++) {
        int sum = 0,n = steps;
        while (n > 0) {                                                             // From one change to the next
            if (p->count[c] <= 0) {
                p->count[c] = _Period(p,c);
                if (c < NOISE) p->high[c] = !p->high[c];
                else if ((p->half = !p->half)) {                                    // (The noise moves every other time.)
                    p->high[NOISE] = p->noise & 1;
                    const int in = (p->control & 4) ? (p->noise ^ (p->noise >> 1)) & 1 : p->noise & 1;
                    p->noise = (p->noise >> 1) | (in << 14);
                }
            }
            const int go = (p->count[c] < n) ? p->count[c] : n;
            if (p->high[c]) sum += go;
            p->count[c] -= go;n -= go;
        }
        all += levels[p->volume[c]] * sum / steps;
    }
    return all;
}
