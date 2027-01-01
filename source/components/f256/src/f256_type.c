// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_type.c
//      Purpose :   Typing text into the F256, as if at its keyboard, and starting programs.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It waits until BASIC does : its cursor has been in the same place for a while. Then it presses the
//      keys that each character has, SHIFT first, as the F256K's keyboard is looked at a row at a time.
//
//      Programs for the F256's kernel are put in memory at the same moment, and started :
//
//          .pgz    pieces, each with its address (in the machine's memory) and size, and where to start
//          .pgx    one piece, that starts at its beginning
//          .kup    blocks of 8K, with a header that says where they go and where to start
//          .bas    a program for SuperBASIC, as text, which its XLOAD command reads from $28000
//

#include <string.h>
#include <stdlib.h>
#include "f256_local.h"

#define RAM_SIZE        (f256.second ? F256_RAM_SIZE_2 : F256_RAM_SIZE)

#define SHIFT           (0xE1)
#define DOWN_FRAMES     (2)
#define UP_FRAMES       (2)
#define LINE_FRAMES     (10)                                                        // Longer, after RETURN
#define STILL_FRAMES    (45)                                                        // The cursor's been there this long
#define BASIC_TEXT      (0x28000)
#define USER_TOP        (0xC000)                                                    // Programs, not the kernel, are below this.

typedef enum { NOTHING,PGZ,PGX,KUP,BAS } KIND;

static char *text = NULL;                                                           // What is left is from here
static int at = 0,wait = 0;
static uint8_t held = 0;                                                            // USB code, 0 if none
static bool shifted = false,ready = false;
static uint32_t still = 0,cursorWas = 0;

static uint8_t *program = NULL;                                                     // To put in memory first
static int programSize = 0;
static KIND kind = NOTHING;
static bool runIt = false;

/**
 * @brief      Type this, once BASIC is ready. Added to what there is.
 */
void F256TypeText(const char *s) {
    const int have = (text != NULL) ? strlen(text + at) : 0;
    char *both = malloc(have + strlen(s) + 1);
    if (both == NULL) return;
    if (have != 0) memcpy(both,text + at,have);
    strcpy(both + have,s);
    free(text);
    text = both;at = 0;
}

bool F256IsTyping(void) { return text != NULL || program != NULL; }

/**
 * @brief      The key for a character, on an American keyboard.
 */
static uint8_t _KeyFor(char c,bool *shift) {
    static const char plain[] = "1234567890\n\x1B\b\t -=[]\\\x01;'`,./";            // From USB code $1E
    static const char other[] = "!@#$%^&*()\x01\x01\x01\x01\x01_+{}|\x01:\"~<>?";
    *shift = false;
    if (c >= 'a' && c <= 'z') return c - 'a' + 4;
    if (c >= 'A' && c <= 'Z') { *shift = true;return c - 'A' + 4; }
    if (c <= 1) return 0;
    const char *p = strchr(plain,c);
    if (p != NULL) return p - plain + 0x1E;
    p = strchr(other,c);
    if (p == NULL) return 0;
    *shift = true;
    return p - other + 0x1E;
}

// *******************************************************************************************
//
//                                          Programs
//
// *******************************************************************************************

static uint32_t _Get(const uint8_t *p,int size) {
    uint32_t n = 0;
    while (size-- > 0) n = (n << 8) | p[size];
    return n;
}

static void _PutPhysical(uint32_t address,const uint8_t *data,uint32_t size) {
    while (size-- > 0) F256WritePhysical(address++,*data++);
}

/**
 * @brief      Put the pieces of a .pgz in memory.
 *
 * @param[in]  store  Do so, or only look
 *
 * @return     Where it starts, or -1 if it isn't right
 */
static int _LoadPGZ(const uint8_t *data,int size,bool store) {
    const int n = (data[0] == 'z') ? 4 : 3;                                         // The size of its numbers
    int32_t start = -1;
    for (int i = 1;i + n * 2 <= size;) {
        const uint32_t address = _Get(data + i,n),length = _Get(data + i + n,n);
        i += n * 2;
        if (length == 0) { start = address & 0xFFFF;continue; }
        if (length > (uint32_t)(size - i) || address + length > RAM_SIZE) return -1;
        if (store) _PutPhysical(address,data + i,length);
        i += length;
    }
    return start;
}

static int _Load(bool store) {
    const uint8_t *d = program;
    switch (kind) {
        case PGZ:   return _LoadPGZ(d,programSize,store);
        case PGX: {
            const uint32_t address = (d[4] << 24) | (d[5] << 16) | (d[6] << 8) | d[7];
            if (address + programSize - 8 > RAM_SIZE) return -1;
            if (store) _PutPhysical(address,d + 8,programSize - 8);
            return address & 0xFFFF;
        }
        case KUP: {
            const uint32_t address = d[3] * F256_BLOCK;
            if (d[3] == 0 || address + programSize > USER_TOP) return -1;
            if (store) _PutPhysical(address,d,programSize);
            return _Get(d + 4,2);
        }
        case BAS:
            if (store) { _PutPhysical(BASIC_TEXT,d,programSize);F256WritePhysical(BASIC_TEXT + programSize,0xFF); }
            return 0;
        default:    return -1;
    }
}

/**
 * @brief      Start what has been put in memory, as the kernel does : the first six blocks of memory are where the
 *             CPU sees them. Not while the kernel is doing something for BASIC.
 *
 * @return     false if it can't be just now.
 */
static bool _Start(void) {
    F256GetRegisters();
    if (F256GetLUT() < 2 || c02.pc >= USER_TOP) return false;
    const int start = _Load(true),lut = F256GetLUT();
    F256WriteMemory(0,0x80 | (lut << 4) | lut);
    for (int i = 0;i < 6;i++) F256WriteMemory(8 + i,i);
    F256WriteMemory(0,lut);
    c02.pc = start;c02.s = 0xFF;c02.p = C02_P_U;
    F256PutRegisters();
    return true;
}

/**
 * @brief      Give the lines of a BASIC program numbers, if it hasn't any, and end each with a RETURN.
 */
static bool _NumberLines(void) {
    int lines = 1;
    for (int i = 0;i < programSize;i++) lines += program[i] == '\n' || program[i] == '\r';
    char *new = malloc(programSize + lines * 8 + 1),*to = new;
    if (new == NULL) return false;
    const uint8_t *p = program,*end = program + programSize;
    int number = 0;
    while (p < end && (*p == ' ' || *p == '\n' || *p == '\r')) p++;
    const bool hasNumbers = p < end && *p >= '0' && *p <= '9';
    while (p < end && *p < 0x80 && *p != 0) {
        const uint8_t *start = p;
        while (p < end && *p != '\n' && *p != '\r' && *p < 0x80 && *p != 0) p++;
        if (p != start) {
            number += 10;
            if (!hasNumbers) to += sprintf(to,"%d ",number);
            memcpy(to,start,p - start);to += p - start;*to++ = '\r';
        }
        while (p < end && (*p == '\n' || *p == '\r')) p++;
    }
    free(program);
    program = (uint8_t *)new;programSize = to - new;
    return true;
}

/**
 * @brief      Put a program in memory once BASIC is ready, and perhaps run it.
 *
 * @param[in]  name  Only what is after its dot matters.
 * @param      data  The file, which is kept (and freed)
 * @param[in]  run   A .bas can be only loaded. The others are always run.
 *
 * @return     NULL, or what is wrong
 */
const char *F256StartProgram(const char *name,uint8_t *data,int size,bool run) {
    const char *dot = strrchr(name,'.');
    free(program);
    program = data;programSize = size;runIt = run;kind = NOTHING;
    if (size > 8 && (data[0] == 'Z' || data[0] == 'z') && dot != NULL && strcasecmp(dot,".pgz") == 0) kind = PGZ;
    else if (size > 8 && memcmp(data,"PGX",3) == 0) kind = PGX;
    else if (size > 8 && data[0] == 0xF2 && data[1] == 0x56) kind = KUP;
    else if (dot != NULL && strcasecmp(dot,".bas") == 0 && _NumberLines()) kind = BAS;
    const char *error = (kind == NOTHING) ? "It isn't a program for the F256" : (_Load(false) < 0) ? "The program is damaged" : NULL;
    if (error != NULL) { free(program);program = NULL; }
    return error;
}

// *******************************************************************************************
//
//                                          Each frame
//
// *******************************************************************************************

/**
 * @brief      Has the cursor been in one place for a while ?
 */
static bool _IsReady(void) {
    const uint8_t *r = tinyVicky.display.control;
    const uint32_t cursor = r[0x14] | (r[0x16] << 8) | ((r[0x10] & 1) << 16);
    if (cursor != cursorWas || (r[0x10] & 1) == 0 || r[0x14] != 0 || ((f256.model == F256_JR || f256.model == F256_JR2) && !F256PS2Started())) still = 0; else still++;
    cursorWas = cursor;
    return still >= STILL_FRAMES;
}

void F256TypeFrame(void) {
    if (text == NULL && program == NULL) return;
    if (wait > 0) { wait--;return; }
    if (!ready) { ready = _IsReady();return; }
    if (program != NULL) {
        if (kind == BAS) { _Load(true);F256TypeText(runIt ? "xgo\n" : "xload\n"); }
        else if (!_Start()) return;
        free(program);program = NULL;
        return;
    }
    if (held != 0) {                                                                // Let go of the last one
        F256KeyChanged(held,false);
        if (shifted) F256KeyChanged(SHIFT,false);
        wait = (held == 0x28) ? LINE_FRAMES : UP_FRAMES;held = 0;shifted = false;
        return;
    }
    const char c = text[at];
    if (c == '\0') { free(text);text = NULL;at = 0;return; }
    bool shift;
    const uint8_t key = _KeyFor(c,&shift);
    if (shift && !shifted) { shifted = true;F256KeyChanged(SHIFT,true);wait = 1;return; }
    at++;
    if (key == 0) return;
    held = key;
    F256KeyChanged(key,true);
    wait = DOWN_FRAMES + ((c == '\\' || c == '`' || c == '~' || c == '|') ? 3 : 0); // (Those are two keys.)
}

void F256TypeReset(void) { ready = false;held = 0;shifted = false;still = 0;wait = 0; }
