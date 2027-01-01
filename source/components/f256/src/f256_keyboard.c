// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_keyboard.c
//      Purpose :   The F256K's keyboard, which is a matrix of 9 by 8.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The kernel drives one of eight lines low (the second 6522's port A) and reads which keys on it are
//      down, on port B. Match It and Which Rules the Night do it the other way round. The layout is an American one, but \ | ` and ~ are the Foenix key and a number. A PC's keys for
//      those press both, and Esc is SHIFT and RUN/STOP. Then the first has to be seen before the second.
//

#include <string.h>
#include "f256_local.h"

#define KEY(row,column) ((row) << 4 | (column))                                     // Row 0 is bit 7 of port A, and columns are
#define EXTRA           (8)                                                         // port B's bits. 8 is on the first 6522.
#define NO_KEY          (0xFF)
#define WAIT            (2)                                                         // Frames between the two of a pair

#define K_FOENIX        KEY(0,5)
#define K_LEFT_SHIFT    KEY(6,7)
#define K_RUN_STOP      KEY(0,7)

typedef struct { uint8_t usb,key,with; } KEYMAP;                                    // with : another, to be down first

static const KEYMAP keys[] = {
    { 0x04,KEY(6,2),NO_KEY },{ 0x05,KEY(4,4),NO_KEY },{ 0x06,KEY(5,4),NO_KEY },     // A B C
    { 0x07,KEY(5,2),NO_KEY },{ 0x08,KEY(6,6),NO_KEY },{ 0x09,KEY(5,5),NO_KEY },     // D E F
    { 0x0A,KEY(4,2),NO_KEY },{ 0x0B,KEY(4,5),NO_KEY },{ 0x0C,KEY(3,1),NO_KEY },     // G H I
    { 0x0D,KEY(3,2),NO_KEY },{ 0x0E,KEY(3,5),NO_KEY },{ 0x0F,KEY(2,2),NO_KEY },     // J K L
    { 0x10,KEY(3,4),NO_KEY },{ 0x11,KEY(3,7),NO_KEY },{ 0x12,KEY(3,6),NO_KEY },     // M N O
    { 0x13,KEY(2,1),NO_KEY },{ 0x14,KEY(0,6),NO_KEY },{ 0x15,KEY(5,1),NO_KEY },     // P Q R
    { 0x16,KEY(6,5),NO_KEY },{ 0x17,KEY(5,6),NO_KEY },{ 0x18,KEY(4,6),NO_KEY },     // S T U
    { 0x19,KEY(4,7),NO_KEY },{ 0x1A,KEY(6,1),NO_KEY },{ 0x1B,KEY(5,7),NO_KEY },     // V W X
    { 0x1C,KEY(4,1),NO_KEY },{ 0x1D,KEY(6,4),NO_KEY },                              // Y Z
    { 0x1E,KEY(0,0),NO_KEY },{ 0x1F,KEY(0,3),NO_KEY },{ 0x20,KEY(6,0),NO_KEY },     // 1 2 3
    { 0x21,KEY(6,3),NO_KEY },{ 0x22,KEY(5,0),NO_KEY },{ 0x23,KEY(5,3),NO_KEY },     // 4 5 6
    { 0x24,KEY(4,0),NO_KEY },{ 0x25,KEY(4,3),NO_KEY },{ 0x26,KEY(3,0),NO_KEY },     // 7 8 9
    { 0x27,KEY(3,3),NO_KEY },                                                       // 0
    { 0x28,KEY(7,1),NO_KEY },{ 0x58,KEY(7,1),NO_KEY },                              // RETURN
    { 0x29,K_RUN_STOP,K_LEFT_SHIFT },{ 0x48,K_RUN_STOP,NO_KEY },                    // Esc, and Pause is RUN/STOP
    { 0x2A,KEY(7,0),NO_KEY },{ 0x4C,KEY(7,0),NO_KEY },{ 0x2B,KEY(1,6),NO_KEY },{ 0x2C,KEY(0,4),NO_KEY },     // Backspace, TAB, space
    { 0x2D,KEY(2,0),NO_KEY },{ 0x2E,KEY(1,0),NO_KEY },                              // - =
    { 0x2F,KEY(2,6),NO_KEY },{ 0x30,KEY(1,1),NO_KEY },                              // [ ]
    { 0x31,KEY(3,3),K_FOENIX },{ 0x32,KEY(3,3),K_FOENIX },{ 0x64,KEY(3,3),K_FOENIX }, // Backslash
    { 0x33,KEY(2,5),NO_KEY },{ 0x34,KEY(1,2),NO_KEY },{ 0x35,KEY(4,3),K_FOENIX },   // ; ' `
    { 0x36,KEY(2,7),NO_KEY },{ 0x37,KEY(2,4),NO_KEY },{ 0x38,KEY(1,7),NO_KEY },     // , . /
    { 0x39,KEY(2,3),NO_KEY },                                                       // CAPS
    { 0x3A,KEY(7,4),NO_KEY },{ 0x3C,KEY(7,5),NO_KEY },{ 0x3E,KEY(7,6),NO_KEY },     // F1 F3 F5
    { 0x40,KEY(7,3),NO_KEY },{ 0x4A,KEY(1,3),NO_KEY },                              // F7 HOME
    { 0x3B,KEY(7,4),K_LEFT_SHIFT },{ 0x3D,KEY(7,5),K_LEFT_SHIFT },{ 0x3F,KEY(7,6),K_LEFT_SHIFT }, // F2 F4 F6
    { 0x41,KEY(7,3),K_LEFT_SHIFT },{ 0x49,KEY(7,0),K_LEFT_SHIFT },{ 0x4D,KEY(1,3),K_LEFT_SHIFT }, // F8 INS END
    { 0x4F,KEY(6,EXTRA),NO_KEY },{ 0x50,KEY(7,2),NO_KEY },                          // Right, left
    { 0x51,KEY(0,EXTRA),NO_KEY },{ 0x52,KEY(7,7),NO_KEY },                          // Down, up
    { 0xE0,KEY(0,2),NO_KEY },{ 0xE4,KEY(0,2),NO_KEY },                              // CTRL
    { 0xE1,KEY(6,7),NO_KEY },{ 0xE5,KEY(1,4),NO_KEY },                              // SHIFTs
    { 0xE2,KEY(1,5),NO_KEY },{ 0xE6,KEY(1,5),NO_KEY },                              // ALT
    { 0xE3,KEY(0,5),NO_KEY },{ 0xE7,KEY(0,5),NO_KEY },                              // The Foenix key
};
#define KEYS            ((int)(sizeof(keys) / sizeof(keys[0])))

static bool down[256];                                                              // By USB code
static uint8_t matrix[8];                                                           // Each row's columns that are down,
static bool extras[8];                                                              // and the other one
static uint8_t laterKey = 0;                                                        // A pair's second is waiting : its USB code
static int later = 0;

static void _Press(int key) {
    if ((key & 15) == EXTRA) extras[key >> 4] = true; else matrix[key >> 4] |= 1 << (key & 15);
}

/**
 * @brief      Make the matrix, from the keys of the PC's that are down.
 */
static void _MakeMatrix(void) {
    const bool shift = down[0xE1] || down[0xE5];
    memset(matrix,0,sizeof(matrix));memset(extras,0,sizeof(extras));
    for (int i = 0;i < KEYS;i++) {
        const KEYMAP *k = &keys[i];
        if (!down[k->usb]) continue;
        if (k->with != NO_KEY) _Press(k->with);
        if (k->with != NO_KEY && later != 0 && laterKey == k->usb) continue;
        int key = k->key;
        if (k->with == K_FOENIX && shift) key = (k->usb == 0x35) ? KEY(4,0) : KEY(3,0); // ~ is 7, and | is 9.
        _Press(key);
    }
    if (f256.model == F256_K2) F256SecondKeys(matrix,extras);
}

/**
 * @brief      A key has gone down, or up. On the F256Jr and Jr2 it goes to its PS/2 port.
 *
 * @param[in]  code  USB's
 */
void F256KeyChanged(uint8_t code,bool isDown) {
    if (down[code] == isDown) return;
    down[code] = isDown;
    if (f256.model == F256_JR || f256.model == F256_JR2) { F256PS2Key(code,isDown);return; }
    if (isDown) for (int i = 0;i < KEYS;i++) if (keys[i].usb == code && keys[i].with != NO_KEY) { laterKey = code;later = WAIT; }
    _MakeMatrix();
}

/**
 * @brief      What is read back. The keys are only switches, so either side can be driven, and the other
 *             read : the kernel drives the rows, and some games the columns.
 *
 * @param      rows     Port A : what drives it, and what it is then. 0 is on
 * @param      columns  Port B, the same
 * @param      extra    The other column, the same
 */
void KEEPINRAM(F256KeyboardJoin)(uint8_t *rows,uint8_t *columns,bool *extra) {
    uint8_t rowsOn = 0,columnsOn = 0;
    bool extraOn = false;
    for (int i = 0;i < 8;i++) {
        const uint8_t row = 0x80 >> i;
        if ((*rows & row) == 0) { columnsOn |= matrix[i];extraOn |= extras[i]; }
        if ((matrix[i] & ~*columns) != 0 || (extras[i] && !*extra)) rowsOn |= row;
    }
    *rows &= ~rowsOn;*columns &= ~columnsOn;*extra = *extra && !extraOn;
}

/**
 * @brief      Each frame : a pair's second key can go down now.
 */
void F256KeyboardFrame(void) { if (later != 0 && --later == 0) _MakeMatrix(); }

void F256KeyboardReset(void) { memset(down,0,sizeof(down));later = 0;_MakeMatrix(); }
