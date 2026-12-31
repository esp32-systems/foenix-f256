// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tinyvicky_registers.c
//      Purpose :   TinyVicky's registers and memory, as the CPU sees them.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From the F256 manual (documents/development/hardware.md). It has parts of all four I/O pages :
//
//          0       $C000 gamma, $CC00 the mouse pointer, $D000 registers, $D800 text's colours, $D900 sprites
//          1       $C000 two fonts, $D000 four sets of colours for graphics
//          2, 3    $C000 the characters on the screen, and their colours
//
//      The registers that the picture is made from are in 'display', which is copied for each line.
//      Colours, sprites and the pointer are too large for that, so TVVideoWrite() is told of each write.
//

#include <string.h>
#include <stdlib.h>
#include "common_module.h"
#include "tinyvicky_module.h"

#define DOTS            (800)                                                       // Across a line, with what isn't shown

TINYVICKY tinyVicky;
static int frames = 0;                                                              // For the cursor
static bool lineOn = false;                                                         // The line interrupt
static int lineAt = 0;

/**
 * @brief      Allocate its memory.
 *
 * @return     false if there isn't enough.
 */
bool TVInitialise(void) {
    uint8_t *all = calloc(4,TV_PAGE);
    if (all == NULL) return false;
    for (int i = 0;i < 4;i++) tinyVicky.page[i] = all + i * TV_PAGE;
    for (int i = 0;i < 2;i++) memcpy(tinyVicky.page[1] + i * TV_FONT,tinyVickyFont,TV_FONT);
    return true;
}

/**
 * @brief      Gamma of 1.8, which it starts with. This is n to the power 1/1.8, scaled to 255, without
 *             needing the maths library : the answer is the first whose 9th power is at least n's 5th.
 */
static int _Gamma(int n) {
    int r = 0;
    while (r < 255) {
        double a = r / 255.0,b = n / 255.0;
        a = a * a * a;a = a * a * a;                                                // To the 9th, and to the 5th
        if (a >= b * b * b * b * b) break;
        r++;
    }
    return r;
}

/**
 * @brief      As it is when turned on, or reset. The characters, colours and fonts stay as they were.
 */
void TVReset(void) {
    memset(&tinyVicky.display,0,sizeof(tinyVicky.display));
    lineOn = false;lineAt = 0;frames = 0;
    for (int i = 0;i < 256;i++) {
        const int g = _Gamma(i);
        for (int j = 0;j < 3;j++) TVWrite(0,0xC000 + j * 0x400 + i,g);
    }
    for (int i = 0;i < TV_SPRITES * 8;i++) TVWrite(0,0xD900 + i,0);
    tinyVicky.changed = true;
}

int TVLines(void) { return (tinyVicky.display.control[1] & TV_70HZ) ? TV_LINES_70 : TV_LINES; }
int TVShownLines(void) { return (tinyVicky.display.control[1] & TV_70HZ) ? TV_SHOWN_70 : TV_SHOWN; }

/**
 * @brief      Where a register in 'display' is.
 *
 * @return     NULL if there isn't one.
 */
static uint8_t *_Register(uint16_t a) {
    TVDISPLAY *d = &tinyVicky.display;
    if (a < 0xD020) return &d->control[a - 0xD000];
    if (a >= 0xD100 && a < 0xD118) return &d->bitmap[0][a - 0xD100];
    if (a >= 0xD200 && a < 0xD224) return &d->map[0][a - 0xD200];
    if (a >= 0xD280 && a < 0xD2A0) return &d->set[0][a - 0xD280];
    if (a >= 0xD6E0 && a < 0xD6E6) return &d->mouse[a - 0xD6E0];
    return NULL;
}

/**
 * @brief      Is this one of its registers (page 0) ?
 */
bool TVIsMine(uint16_t a) {
    return a < 0xD400 || (a >= 0xD6E0 && a < 0xD6E9) || (a >= 0xD800 && a < 0xD880) || (a >= 0xD900 && a < 0xDB00);
}

/**
 * @brief      The beam's row, as a program reads it. This is counted from the sync, but the line that interrupts is
 *             counted from the top of the picture : the F256's own ball demo only works like that.
 */
static int _Row(void) {
    return (tinyVicky.line + ((tinyVicky.display.control[1] & TV_70HZ) ? TV_TOP_70 : TV_TOP)) % TVLines();
}

/**
 * @brief      Read a register, or memory on page 0.
 *
 * @param[in]  column  Where the beam is across the line, in dots
 */
uint8_t TVRead(uint16_t a,int column) {
    switch (a) {
        case 0xD018: return column;
        case 0xD019: return column >> 8;
        case 0xD01A: return _Row();
        case 0xD01B: return _Row() >> 8;
    }
    if (a >= 0xD000) {
        const uint8_t *r = _Register(a);
        if (r != NULL) return *r;
    }
    return tinyVicky.page[0][a & (TV_PAGE - 1)];
}

/**
 * @brief      The mouse pointer in its other mode : it is given what the mouse sends, and moves itself.
 */
static void _MouseByte(int n,uint8_t data) {
    static uint8_t first = 0,second = 0;
    uint8_t *m = tinyVicky.display.mouse;
    if (n == 0) first = data;
    if (n == 1) second = data;
    if (n != 2 || (m[0] & 2) == 0) return;
    int x = (m[2] | (m[3] << 8)) + second - ((first & 0x10) ? 256 : 0);
    int y = (m[4] | (m[5] << 8)) - (data - ((first & 0x20) ? 256 : 0));             // (Up is more, to a mouse.)
    if (x < 0) x = 0;
    if (x > 639) x = 639;
    if (y < 0) y = 0;
    if (y >= TVShownLines()) y = TVShownLines() - 1;
    m[2] = x;m[3] = x >> 8;m[4] = y;m[5] = y >> 8;
}

/**
 * @brief      Is the cursor to be seen in this frame ? It flashes every 1, 1/2, 1/4 or 1/5 of a second.
 */
static void _SetCursor(void) {
    static const uint8_t periods[4] = { 60,30,15,12 };
    const int control = tinyVicky.display.control[0x10],period = periods[(control >> 1) & 3];
    const bool on = (control & 1) != 0 && ((control & 8) != 0 || (frames % period) * 2 < period);
    if (on != tinyVicky.display.cursor) tinyVicky.changed = true;
    tinyVicky.display.cursor = on;
}

/**
 * @brief      Write to a register, or its memory.
 *
 * @param[in]  page  The I/O page
 */
void TVWrite(int page,uint16_t a,uint8_t data) {
    const uint32_t offset = a & (TV_PAGE - 1);
    if (page == 0 && a >= 0xD000) {
        if (a >= 0xD018 && a < 0xD01C) {                                            // Not where the beam is, but these.
            if (a == 0xD018) lineOn = (data & 1) != 0;
            if (a == 0xD019) lineAt = (lineAt & 0xF00) | data;
            if (a == 0xD01A) lineAt = (lineAt & 0x0FF) | ((data & 15) << 8);
            return;
        }
        if (a >= 0xD6E6 && a < 0xD6E9) { _MouseByte(a - 0xD6E6,data);tinyVicky.changed = true;return; }
        uint8_t *r = _Register(a);
        if (r != NULL) {
            if (*r == data) return;
            *r = data;tinyVicky.changed = true;
            if (a == 0xD010) _SetCursor();
            return;
        }
    }
    uint8_t *p = tinyVicky.page[page] + offset;
    if (*p == data) return;
    *p = data;
    tinyVicky.changed = true;
    if (page == 0 || (page == 1 && a >= 0xD000)) TVVideoWrite((page << 16) | a,data);
}

/**
 * @brief      The beam has got to the start of a line.
 *
 * @return     true if it is the one to interrupt at.
 */
bool TVStartLine(int line) {
    tinyVicky.line = line;
    return lineOn && line == lineAt;
}

void TVFrame(void) { frames = (frames + 1) % 60;_SetCursor(); }
