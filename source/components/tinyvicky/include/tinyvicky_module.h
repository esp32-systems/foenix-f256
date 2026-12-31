// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tinyvicky_module.h
//      Purpose :   TinyVicky, the F256's video : its registers, for the CPU.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define TV_LINES            (525)                                                   // Of a frame at 60Hz,
#define TV_LINES_70         (449)                                                   // and at 70Hz.
#define TV_SHOWN            (480)
#define TV_SHOWN_70         (400)
#define TV_TOP              (35)                                                    // Lines from the sync to the picture
#define TV_TOP_70           (37)
#define TV_PAGE             (0x2000)                                                // Each of its pages of memory
#define TV_SPRITES          (64)

//
//      The first register, $D000, and the second.
//
#define TV_TEXT             (0x01)
#define TV_OVERLAY          (0x02)
#define TV_GRAPHICS         (0x04)
#define TV_BITMAPS          (0x08)
#define TV_TILES            (0x10)
#define TV_SPRITES_ON       (0x20)
#define TV_GAMMA            (0x40)
#define TV_BLANK            (0x80)
#define TV_70HZ             (0x01)
#define TV_DOUBLE_X         (0x02)
#define TV_DOUBLE_Y         (0x04)
#define TV_FONT_OVERLAY     (0x10)
#define TV_FONT_SET         (0x20)

//
//      Everything that a line is drawn from but for memory, copied as each line ends.
//
typedef struct {
    uint8_t control[32];                                                            // $D000
    uint8_t bitmap[3][8];                                                           // $D100
    uint8_t map[3][12];                                                             // $D200
    uint8_t set[8][4];                                                              // $D280
    uint8_t mouse[6];                                                               // $D6E0
    bool cursor;                                                                    // It is there, and not flashed off.
} TVDISPLAY;

typedef struct {
    TVDISPLAY display;
    uint8_t *page[4];                                                               // The four I/O pages, 8K each. Only the
                                                                                    // parts that are memory are used.
    int line;                                                                       // The beam's
    bool changed;                                                                   // Something has, since this was cleared.
} TINYVICKY;

extern TINYVICKY tinyVicky;

#define TV_FONT         (0x800)                                                     // A set of characters
extern const uint8_t tinyVickyFont[TV_FONT];                                        // What both start as

bool TVInitialise(void);                                                            // false if there isn't the memory
void TVReset(void);
bool TVIsMine(uint16_t address);                                                    // Is this address on page 0 one of its ?
uint8_t TVRead(uint16_t address,int column);                                        // Page 0. column is the beam's, in dots
void TVWrite(int page,uint16_t address,uint8_t data);                               // Any page
int TVLines(void);                                                                  // In a frame, as it is now
int TVShownLines(void);
bool TVStartLine(int line);                                                         // true if it should interrupt
void TVFrame(void);                                                                 // Each frame : the cursor's flashing

//
//      The machine does this one : colours, sprites and so on have changed, and the drawing has its own copy.
//      The address has the page in bits 16 and 17.
//
void TVVideoWrite(uint32_t address,uint8_t data);
