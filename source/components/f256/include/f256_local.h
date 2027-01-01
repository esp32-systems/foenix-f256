// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_local.h
//      Purpose :   The Foenix F256 : what its files share.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "f256_module.h"
#include "cpu65c02.h"
#include "via_module.h"
#include "tinyvicky_module.h"

typedef struct {
    uint64_t clock;                                                                 // Cycles, up to the start of this run
    uint64_t runEnd;                                                                // and to where it was asked to get to
    uint64_t lineStart;                                                             // When this line began
    uint32_t frames;
    VIA via0,via1;                                                                  // The second is only in the F256K
    bool resetWanted;                                                               // By a program
    bool c816;                                                                      // It has a 65C816. Set by a reset
    F256MODEL model;                                                                // The same
    bool second;                                                                    // It is a K2 or Jr2
    int fast;                                                                       // 1 if the CPU has twice the usual clock
} F256MACHINE;

extern F256MACHINE f256;

//
//      f256_memory.c : the memory map, and the CPU in it.
//
bool F256MemoryInitialise(void);
void F256MemoryReset(bool hard);
uint8_t *F256Physical(void);                                                         // RAM, from 0
void F256SetExpansionWrite(bool canWrite,bool there);

//
//      f256_io.c : page 0 of the I/O, $C000 to $DFFF. Each is given the time.
//
uint8_t F256ReadIO(uint16_t address,uint64_t now);
void F256WriteIO(uint16_t address,uint8_t data,uint64_t now);
void F256IOReset(void);
void F256KeyboardPort(uint64_t now);                                                 // The keys' lines may have changed

//
//      f256_interrupt.c. The numbers are the group * 8 + the bit.
//
enum {
    F256_INT_FRAME,F256_INT_LINE,F256_INT_KEYBOARD,F256_INT_MOUSE,F256_INT_TIMER0,F256_INT_TIMER1,F256_INT_DMA,F256_INT_CARTRIDGE,
    F256_INT_UART,F256_INT_CLOCK = 12,F256_INT_VIA0,F256_INT_VIA1,F256_INT_CARD,F256_INT_SOURCES = 24
};
void F256InterruptReset(void);
uint8_t F256InterruptRead(int reg);
void F256InterruptWrite(int reg,uint8_t data);
void F256Interrupt(int source);                                                      // It asks, once
void F256InterruptLevel(int source,bool on);                                         // Or for as long as this is on
void F256UpdateInterrupts(uint64_t now);                                             // Look at the VIAs
uint32_t F256NextInterrupt(uint64_t now);                                            // How long a run can be

//
//      f256_timer.c : two timers. 0 counts dots, and 1 frames.
//
void F256TimerReset(uint64_t now);
uint8_t F256TimerRead(int reg,uint64_t now);
void F256TimerWrite(int reg,uint8_t data,uint64_t now);
void F256TimerUpdate(uint64_t now);
void F256TimerFrame(void);
uint32_t F256TimerNext(uint64_t now);

//
//      f256_dma.c
//
void F256DMAReset(void);
uint8_t F256DMARead(int reg);
void F256DMAWrite(int reg,uint8_t data);
bool F256DMAWaiting(void);                                                           // It has something to do, in the vertical blank
int F256DMARun(int cycles);                                                          // Do some, while the CPU is stopped : the time taken

//
//      f256_clock.c : the bq4802, which has the time.
//
void F256ClockReset(uint64_t now);
uint8_t F256ClockRead(int reg);
void F256ClockWrite(int reg,uint8_t data,uint64_t now);
void F256ClockUpdate(uint64_t now);
void F256ClockFrame(void);
uint32_t F256ClockNext(uint64_t now);

//
//      f256_ps2.c, f256_uart.c, f256_keyboard.c
//
void F256PS2Reset(void);
uint8_t F256PS2Read(int reg,bool peek);
void F256PS2Write(int reg,uint8_t data);
void F256PS2Key(uint8_t usbCode,bool isDown);                                        // On the F256Jr
void F256PS2Frame(void);
bool F256PS2Started(void);
void F256UartReset(void);
uint8_t F256UartRead(int reg,bool peek);
void F256UartWrite(int reg,uint8_t data);
void F256UartFrame(void);
void F256KeyboardReset(void);
void F256KeyboardFrame(void);
void F256KeyboardJoin(uint8_t *rows,uint8_t *columns,bool *extra);                   // Through the keys that are down. 0 is on

//
//      f256_sdcard.c, f256_folder.c
//
typedef bool (*BLOCKWRITER)(uint32_t block,const uint8_t *data);
bool F256Format(BLOCKWRITER write,int megabytes);
uint8_t F256CardRead(int card,int reg);
void F256CardWrite(int card,int reg,uint8_t data);
bool F256CardThere(void);
void F256CardFrame(void);
bool F256FolderOpen(const char *name,uint32_t *blocks);                              // A directory as a card
void F256FolderClose(void);
bool F256FolderRead(uint32_t block,uint8_t *data);
bool F256FolderWrite(uint32_t block,const uint8_t *data);
void F256FolderSync(void);

//
//      f256_second.c : what only the K2 and Jr2 have, at $DD40 to $DDFF.
//
void F256SecondReset(void);
uint8_t F256SecondRead(int reg,bool peek);
void F256SecondWrite(int reg,uint8_t data);
void F256SecondKeys(const uint8_t *rows,const bool *extras);                         // The K2's keys, when they change

//
//      f256_sound.c
//
bool F256SoundInitialise(void);
void F256SoundReset(void);
void F256SoundWrite(uint16_t address,uint8_t data,uint64_t now);                     // $D400 to $D61F
uint8_t F256SoundRead(uint16_t address,uint64_t now);
void F256SoundSystem(uint8_t control,uint8_t mixing,uint64_t now);                   // $D6A0 and $D6A1 : the buzzer, and stereo
void F256SoundLine(void);                                                            // Each line : the machine has got to here
void F256SoundFrame(void);

void F256CPUReset(void);                                                             // f256_cpu.c
void F256CPUNMI(void);
void F256SetIRQ(bool on);
void F256StopCPU(void);
void F256CountCycles(int cycles);                                                    // f256_run.c
void F256TypeFrame(void);                                                            // f256_type.c, each frame
void F256TypeReset(void);
