// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_module.h
//      Purpose :   The Foenix F256, for the application, the menu, control.py and the debugger.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"

//
//      The CPU's clock is a quarter of the dots', 6.29375MHz, which is 1007 cycles every 160 microseconds.
//
#define F256_CLOCK           (6293750)
#define F256_TO_US(cycles)   ((cycles) * 160 / 1007)
#define F256_LINE_CYCLES     (200)
#define F256_FRAME_CYCLES    (105000)                                                // At 60Hz. It is less at 70Hz.
#define F256_MAX_SPEED       (16)

#define F256_BLOCK           (0x2000)                                                // The MMU's
#define F256_RAM_SIZE        (0x80000)
#define F256_RAM_SIZE_2      (0x200000)                                              // The K2's, and Jr2's
#define F256_FLASH           (0x200000)                                              // Where it is kept here
#define F256_FLASH_SIZE      (0x80000)
#define F256_EXPANSION       (0x280000)
#define F256_EXPANSION_SIZE  (0x40000)
#define F256_MEMORY_SIZE     (0x2C0000)

typedef enum { F256_K,F256_JR,F256_K2,F256_JR2,F256_MODELS } F256MODEL;
typedef enum { F256_USUAL_CORE,F256_CORE_1X,F256_CORE_2X } F256CORE;                 // How fast its CPU is. The usual is 2x in the last two
typedef enum { F256_NOTHING,F256_EXTRA_RAM,F256_CARTRIDGE } F256EXPANSION;           // What is in the expansion socket

typedef struct {
    uint64_t cycles,busy;                                                           // CPU's, and microseconds spent
    uint32_t frames,drawn;
} F256STATISTICS;

bool F256Initialise(void);                                                           // false if there isn't the memory
void F256LoadFlash(int block,const uint8_t *data,int size);                          // From one of its 64 blocks
void F256SetModel(F256MODEL model);                                                  // From the next reset
F256MODEL F256GetModel(void);
const char *F256GetModelName(F256MODEL model);
void F256SetCore(F256CORE core);                                                     // From the next reset
F256CORE F256GetCore(void);
bool F256IsSecond(void);                                                             // It is a K2 or Jr2 now
void F256LoadSecondFlash(int block,const uint8_t *data,int size);                    // What a K2 or Jr2 has in a block instead
void F256SetC816(bool on);                                                           // A 65C816, from the next reset
bool F256GetC816(void);
bool F256IsC816(void);                                                               // It has one now
bool F256IsStopped(void);                                                            // By STP
void F256GetRegisters(void);                                                         // To c02, from the 65C816 if it has one,
void F256PutRegisters(void);                                                         // and back.
void F256SetSwitches(uint8_t on);                                                    // The eight DIP switches : 1 is on
uint8_t F256GetSwitches(void);
void F256SetExpansion(F256EXPANSION what);                                           // Nothing, or RAM
F256EXPANSION F256GetExpansion(void);
bool F256InsertCartridge(const char *name);                                          // A file on the storage. Then reset
void F256RemoveCartridge(void);
const char *F256GetCartridge(void);                                                  // "" if there isn't one
void F256Reset(bool hard);                                                           // true clears memory too

bool F256InsertCard(const char *name);                                               // An SD card image, on the storage
bool F256InsertDirectory(const char *name);                                          // Or a directory of it, as a card (on the PC)
bool F256IsDirectoryCard(void);
void F256EjectCard(void);
const char *F256GetCard(void);                                                       // "" if there isn't one
bool F256InsertSecondCard(const char *name);                                         // The one inside a K2 or Jr2. "" takes it out
const char *F256GetSecondCard(void);
int F256NewCard(const char *name,int megabytes);                                     // Make an empty one : 0 or an error

void F256Close(void);                                                                // Before the program ends : save things
void F256RunFrame(bool draw);                                                        // One frame, now
uint32_t F256GetFrameCount(void);

bool F256Update(void);                                                               // Real time : call it all the time
void F256SetSpeed(int times);                                                        // 0 is flat out
int F256GetSpeed(void);
void F256Pause(bool on);
bool F256IsPaused(void);
void F256RunFrames(uint32_t frames);                                                 // Then pause
uint32_t F256FramesLeft(void);
void F256DrawNextFrame(void);
void F256SetScaled(bool on);                                                         // 1.5 times, or as it is in the middle
bool F256IsScaled(void);
const F256STATISTICS *F256GetStatistics(void);

//
//      As the CPU sees it now, but reading does nothing else.
//
uint8_t F256ReadMemory(uint16_t address);
void F256WriteMemory(uint16_t address,uint8_t data);
uint8_t F256PeekIO(uint16_t address);                                                // Page 0 of the I/O, whatever is there now
uint8_t F256ReadPhysical(uint32_t address);                                          // RAM, then flash and expansion
uint32_t F256PhysicalSize(void);                                                     // $140000, or $2C0000 in a K2 or Jr2
void F256WritePhysical(uint32_t address,uint8_t data);
uint8_t F256GetSlot(int lut,int slot);                                               // The MMU's
uint8_t F256GetExtensions(int lut,int half);                                         // The K2's and Jr2's $0002 and $0003
int F256GetLUT(void);                                                                // The one in use

void F256MakeSound(int16_t *stereo,int frames);                                      // The sound source, at 48kHz
bool F256StartRecording(const char *name);                                           // The sound, to a .wav (on the PC), and
void F256StopRecording(void);                                                        // not played. Exact at any speed
void F256SetSID8580(bool on);
bool F256IsSID8580(void);

void F256KeyChanged(uint8_t usbCode,bool isDown);                                    // From any task
void F256MouseMoved(int dx,int dy,int wheel,uint8_t buttons);                        // dy is down, buttons left right middle

//
//      The two joysticks, and four pads. A pad's are in the order that a SNES pad sends them ; -1 is no pad.
//
#define F256_JOY_UP          (0x01)
#define F256_JOY_DOWN        (0x02)
#define F256_JOY_LEFT        (0x04)
#define F256_JOY_RIGHT       (0x08)
#define F256_JOY_FIRE        (0x10)                                                  // And two more above it
#define F256_JOYSTICKS       (2)
void F256SetJoystick(int n,int buttons);

#define F256_PADS            (4)
#define F256_PAD_B           (0x8000)
#define F256_PAD_Y           (0x4000)
#define F256_PAD_SELECT      (0x2000)
#define F256_PAD_START       (0x1000)
#define F256_PAD_UP          (0x0800)
#define F256_PAD_DOWN        (0x0400)
#define F256_PAD_LEFT        (0x0200)
#define F256_PAD_RIGHT       (0x0100)
#define F256_PAD_A           (0x0080)
#define F256_PAD_X           (0x0040)
#define F256_PAD_L           (0x0020)
#define F256_PAD_R           (0x0010)
void F256SetPad(int pad,int buttons);

void F256TypeText(const char *text);                                                 // Once BASIC is ready
bool F256IsTyping(void);
const char *F256StartProgram(const char *name,uint8_t *data,int size,bool run);      // A .pgz, .pgx, .kup, .bas or .bin : NULL,
                                                                                    // or what is wrong. The data is freed.
