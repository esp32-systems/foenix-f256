// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_video.h
//      Purpose :   The picture : drawing it from TinyVicky's, on the other core.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

bool F256VideoInitialise(void);
void F256VideoStartFrame(bool draw);
void F256VideoEndLine(int line);
void F256VideoEndFrame(void);
bool F256VideoReady(void);                                                           // It has finished the last one.
void F256RedrawAll(void);
void F256VideoFlush(void);                                                           // Do all that is queued, now

//
//      f256_scaler.c
//
#define F256_STRIP           (16)                                                    // Lines
bool F256ScalerAllocate(void);
bool F256ScalerInitialise(void);
uint32_t *F256ScalerStrip(void);                                                      // 640 across, blue green red
void F256ScalerSet(bool scaled);
void F256ScalerSend(int y,int lines);
void F256ScalerWait(void);
uint8_t *F256FrameBuffer(void);                                                      // (Without waiting for the drawing)
