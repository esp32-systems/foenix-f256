// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sn76489_module.h
//      Purpose :   The SN76489 sound generator. There can be more than one.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define PSG_CLOCK           (3579545)
#define PSG_CLOCKS_A_STEP   (16)                                                    // Everything counts at a 16th of it.

typedef struct {
    uint16_t tone[3];                                                               // Half a wave, in steps
    uint8_t volume[4],control;                                                      // 15 is off. The last is the noise's.
    int count[4];
    bool high[4],half;
    uint16_t noise;
    uint8_t latched;                                                                // Channel * 2, + 1 for its volume
} PSG;

void PSGReset(PSG *p);
void PSGWrite(PSG *p,uint8_t data);
int PSGMake(PSG *p,int steps);                                                      // The next so many, averaged : 0 to 16380
