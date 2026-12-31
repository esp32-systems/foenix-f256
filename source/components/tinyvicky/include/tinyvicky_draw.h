// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tinyvicky_draw.h
//      Purpose :   TinyVicky's picture, a line at a time. It can be drawn by another core.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "tinyvicky_module.h"

#define TV_WIDTH            (640)

bool TVDrawInitialise(void);                                                        // false if there isn't the memory
void TVDrawSetMemory(const uint8_t *ram,uint32_t size);                             // What pictures are in : a power of 2
void TVDrawWrite(uint32_t address,uint8_t data);                                    // What TVVideoWrite() was given
const uint32_t *TVDrawLine(const TVDISPLAY *d,int y);                               // 640 of $RRGGBB. y is 0 to 479
