// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      opl3_module.h
//      Purpose :   The YMF262 (OPL3) FM sound chip.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define OPL3_CLOCK          (14318180)
#define OPL3_CLOCKS         (288)                                                   // For each sample : 49,716 a second

bool OPL3Initialise(void);                                                          // false if there isn't the memory
void OPL3Reset(void);
void OPL3Write(int reg,uint8_t data);                                               // $000 to $1FF
void OPL3Make(int16_t *stereo,int frames);                                          // At its own rate
bool OPL3IsSilent(void);                                                            // Every note has died away.
