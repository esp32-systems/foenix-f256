// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_sdcard.c
//      Purpose :   The SD card, at $DD00 : an image file, and making a new one.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The card is told what to do a byte at a time, by SPI : six bytes of command, then it answers. A
//      block is 512 bytes with a token ($FE) before it, and two bytes of CRC (not checked) after. It is
//      always ready, and a transfer takes no time. It is an SDHC card, so addresses are blocks.
//
//      The K2 and Jr2 have another inside them, with its own registers. It is always an image.
//
//      On the PC the first can be a directory instead of an image : f256_folder.c makes the blocks of it.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "f256_local.h"
#include "storage_module.h"

#define BLOCK           (512)
#define CACHE           (16)                                                        // Blocks read at once
#define TOKEN           (0xFE)
#define SYNC_FRAMES     (30)                                                        // Writes are really there after this

#define CARDS           (2)

typedef struct {
    int32_t image;                                                                  // The file, or -1
    bool folder;                                                                    // It is a directory (the first only)
    uint8_t control,received;                                                       // The registers
    uint32_t blocks;                                                                // How big it is
    char imageName[FS_MAXFILENAMESIZE * 2 + 1];
    uint8_t *cache;
    int32_t cacheAt;                                                                // The first block in it
    uint8_t command[6];
    int commandSize;
    uint8_t answer[BLOCK + 24];                                                     // To be sent
    int answerSize,answerAt;
    bool idle,application;                                                          // application : CMD55, so ACMD next
    bool readingOn;                                                                 // CMD18 : block after block
    uint32_t block;                                                                 // Being read or written
    enum { NO_WRITE,WAIT_TOKEN,WRITING } writeState;
    uint8_t written[BLOCK + 2];
    int writtenSize,syncIn;
} CARD;

static CARD cards[CARDS] = { { .image = -1,.received = 0xFF,.cacheAt = -1,.idle = true },{ .image = -1,.received = 0xFF,.cacheAt = -1,.idle = true } };
static CARD *c = cards;                                                             // The one in use. Anything public sets it

// *******************************************************************************************
//
//                                          The file
//
// *******************************************************************************************

static bool _ReadBlock(uint32_t n,uint8_t *data) {
    const int32_t first = n - n % CACHE;
    if (n >= c->blocks) return false;
    if (c->folder) return F256FolderRead(n,data);
    if (c->cacheAt != first) {
        c->cacheAt = -1;
        const int wanted = (c->blocks - first < CACHE) ? c->blocks - first : CACHE;
        if (FSSeek(c->image,first * BLOCK) != 0 || FSRead(c->image,c->cache,wanted * BLOCK) != wanted * BLOCK) return false;
        c->cacheAt = first;
    }
    memcpy(data,c->cache + (n % CACHE) * BLOCK,BLOCK);
    return true;
}

static bool _WriteBlock(uint32_t n,uint8_t *data) {
    if (n >= c->blocks) return false;
    if (c->folder) { c->syncIn = SYNC_FRAMES;return F256FolderWrite(n,data); }
    if (c->cacheAt == (int32_t)(n - n % CACHE)) memcpy(c->cache + (n % CACHE) * BLOCK,data,BLOCK);
    c->syncIn = SYNC_FRAMES;
    return FSSeek(c->image,n * BLOCK) == 0 && FSWrite(c->image,data,BLOCK) == BLOCK;
}

// *******************************************************************************************
//
//                                          The card
//
// *******************************************************************************************

static void _Answer(uint8_t data) { if (c->answerSize < (int)sizeof(c->answer)) c->answer[c->answerSize++] = data; }

/**
 * @brief      Send a block of data : the token, it, and a CRC.
 */
static void _AnswerData(const uint8_t *data,int size) {
    if (c->answerSize + size + 4 > (int)sizeof(c->answer)) return;
    _Answer(0xFF);_Answer(TOKEN);
    memcpy(c->answer + c->answerSize,data,size);c->answerSize += size;
    _Answer(0xFF);_Answer(0xFF);
}

static void _AnswerBlock(void) {
    uint8_t data[BLOCK];
    if (_ReadBlock(c->block,data)) _AnswerData(data,BLOCK); else { _Answer(0xFF);_Answer(0x08);c->readingOn = false; }
}

/**
 * @brief      CMD9 : how big it is, and what it can do. As an SDHC card's.
 */
static void _AnswerCSD(void) {
    const uint32_t size = c->blocks / 1024 - 1;
    const uint8_t csd[16] = { 0x40,0x0E,0x00,0x32,0x5B,0x59,0x00,(size >> 16) & 0x3F,size >> 8,size,0x7F,0x80,0x0A,0x40,0x00,0x01 };
    _AnswerData(csd,16);
}

/**
 * @brief      All six bytes of a command are here.
 */
static void _Command(void) {
    const int number = c->command[0] & 0x3F;
    const uint32_t value = ((uint32_t)c->command[1] << 24) | (c->command[2] << 16) | (c->command[3] << 8) | c->command[4];
    const bool isApplication = c->application;
    c->answerSize = c->answerAt = 0;c->readingOn = c->application = false;c->writeState = NO_WRITE;
    _Answer(0xFF);                                                                  // It answers a byte later
    if (isApplication && number == 41) { c->idle = false;_Answer(0);return; }       // (It starts at once.)
    switch(number) {
        case 0:     c->idle = true;_Answer(1);return;
        case 8:     _Answer(c->idle);_Answer(0);_Answer(0);_Answer(c->command[3] & 15);_Answer(c->command[4]);return;
        case 55:    c->application = true;_Answer(c->idle);return;
        case 58:    _Answer(c->idle);_Answer(c->idle ? 0x40 : 0xC0);_Answer(0xFF);_Answer(0x80);_Answer(0);return;
        case 59:                                                                    // CRCs on or off
        case 16:    _Answer(c->idle);return;                                        // The size of a block, which is fixed
    }
    if (c->idle) { _Answer(5);return; }                                             // Not until it has started
    c->block = value;
    switch(number) {
        case 9:     _Answer(0);_AnswerCSD();return;
        case 10:    _Answer(0);_AnswerData((const uint8_t *)"\1XXF256SD\x10\0\0\0\1\1\x8C\1",16);return;
        case 12:    _Answer(0);return;
        case 13:    _Answer(0);_Answer(0);return;
        case 17:    if (value >= c->blocks) _Answer(0x40); else { _Answer(0);_AnswerBlock(); }
                    return;
        case 18:    if (value >= c->blocks) _Answer(0x40); else { _Answer(0);c->readingOn = true;_AnswerBlock(); }
                    return;
        case 24:    _Answer(value >= c->blocks ? 0x40 : 0);
                    if (value < c->blocks) c->writeState = WAIT_TOKEN;
                    return;
    }
    _Answer(4);                                                                     // Not one it knows
}

/**
 * @brief      Send a byte to the card, and have one back.
 */
static uint8_t _Transfer(uint8_t data) {
    if (c->writeState == WAIT_TOKEN && c->answerAt == c->answerSize && data == TOKEN) {
        c->writeState = WRITING;c->writtenSize = 0;
        return 0xFF;
    }
    if (c->writeState == WRITING) {
        c->written[c->writtenSize++] = data;
        if (c->writtenSize == sizeof(c->written)) {
            c->writeState = NO_WRITE;c->answerSize = c->answerAt = 0;
            _Answer(_WriteBlock(c->block,c->written) ? 0xE5 : 0xED);                // Accepted, or an error
        }
        return 0xFF;
    }
    if (c->commandSize > 0 || (data & 0xC0) == 0x40) {                              // A command starts 01.
        c->command[c->commandSize++] = data;
        if (c->commandSize == 6) { c->commandSize = 0;_Command(); }
        return 0xFF;
    }
    if (c->answerAt == c->answerSize && c->readingOn) { c->answerSize = c->answerAt = 0;c->block++;_AnswerBlock(); }
    return (c->answerAt < c->answerSize) ? c->answer[c->answerAt++] : 0xFF;
}

static void _Select(void) {
    c->commandSize = c->answerSize = c->answerAt = 0;c->writeState = NO_WRITE;c->readingOn = false;
}

static bool _IsThere(void) { return c->image >= 0 || c->folder; }

//
//      The registers : control (bit 0 selects the card, and bit 7 is busy, which it never is), and data.
//
uint8_t F256CardRead(int card,int reg) {
    c = &cards[card];
    return (reg == 0) ? c->control & 3 : (reg == 1) ? c->received : 0;
}

void F256CardWrite(int card,int reg,uint8_t data) {
    c = &cards[card];
    if (reg == 0) {
        if ((c->control ^ data) & 1) _Select();
        c->control = data;
    } else if (reg == 1) c->received = ((c->control & 1) && _IsThere()) ? _Transfer(data) : 0xFF;
}

bool F256CardThere(void) { return cards[0].image >= 0 || cards[0].folder; }

// *******************************************************************************************
//
//                                      Cards in and out
//
// *******************************************************************************************

/**
 * @brief      Take the one in use out. Only the first has a switch to say so.
 */
static void _Eject(void) {
    if (c->image >= 0) FSClose(c->image);
    if (c->folder) F256FolderClose();
    if (c == cards && F256CardThere()) F256Interrupt(F256_INT_CARD);
    c->image = -1;c->folder = false;c->imageName[0] = '\0';c->syncIn = 0;
}

void F256EjectCard(void) { c = cards;_Eject(); }

/**
 * @brief      Put an image in the one in use.
 *
 * @param[in]  name  An image, on the storage
 *
 * @return     false if it can't be read.
 */
static bool _Insert(const char *name) {
    _Eject();
    if (c->cache == NULL && (c->cache = malloc(BLOCK * CACHE)) == NULL) return false;
    snprintf(c->imageName,sizeof(c->imageName),"%s",name);
    c->image = FSOpenMode(c->imageName,FSMODE_READ | FSMODE_WRITE);
    if (c->image < 0) { c->imageName[0] = '\0';return false; }
    c->blocks = (uint32_t)FSSize(c->image) / BLOCK;
    FSFastSeek(c->image);
    c->cacheAt = -1;c->idle = true;c->application = false;
    _Select();
    if (c == cards) F256Interrupt(F256_INT_CARD);
    return true;
}

bool F256InsertCard(const char *name) { c = cards;return _Insert(name); }

bool F256InsertSecondCard(const char *name) {
    c = &cards[1];
    if (name[0] == '\0') { _Eject();return true; }
    return _Insert(name);
}

const char *F256GetSecondCard(void) { return cards[1].imageName; }

/**
 * @brief      Put a card in that is made from a directory (on the PC). What is written to it goes back there.
 *
 * @return     false if it can't be done.
 */
bool F256InsertDirectory(const char *name) {
    F256EjectCard();
    if (!F256FolderOpen(name,&c->blocks)) return false;
    snprintf(c->imageName,sizeof(c->imageName),"%s",name);
    c->folder = true;c->idle = true;c->application = false;
    _Select();
    F256Interrupt(F256_INT_CARD);
    return true;
}

bool F256IsDirectoryCard(void) { return cards[0].folder; }

const char *F256GetCard(void) { return cards[0].imageName; }

/**
 * @brief      Each frame : a while after the last write, make sure it is all there.
 */
void F256CardFrame(void) {
    for (c = cards;c < cards + CARDS;c++) {
        if (c->syncIn != 0 && --c->syncIn == 0) { if (c->folder) F256FolderSync(); else FSSync(c->image); }
    }
    c = cards;
}

// *******************************************************************************************
//
//                                          A new one
//
// *******************************************************************************************

#define PARTITION       (2048)                                                      // Where it starts, in blocks
#define RESERVED        (32)

static void _Put(uint8_t *to,uint32_t value,int size) {
    while (size-- > 0) { *to++ = value;value >>= 8; }
}

static int32_t newFile;                                                             // An image being made

static bool _WriteImage(uint32_t block,const uint8_t *data) {
    return FSSeek(newFile,block * BLOCK) == 0 && FSWrite(newFile,(void *)data,BLOCK) == BLOCK;
}

/**
 * @brief      Write a block of an empty card, and clear it for the next.
 */
static bool _WriteNew(BLOCKWRITER write,uint32_t at,uint8_t *data) {
    const bool ok = write(at,data);
    memset(data,0,BLOCK);
    return ok;
}

/**
 * @brief      Fill in the first block of the partition.
 */
static void _BootBlock(uint8_t *b,uint32_t size,int cluster,uint32_t fat) {
    memcpy(b,"\xEB\x58\x90" "MSWIN4.1",11);
    _Put(b + 11,BLOCK,2);b[13] = cluster;_Put(b + 14,RESERVED,2);b[16] = 2;b[21] = 0xF8;
    _Put(b + 24,63,2);_Put(b + 26,255,2);_Put(b + 28,PARTITION,4);_Put(b + 32,size,4);_Put(b + 36,fat,4);
    _Put(b + 44,2,4);_Put(b + 48,1,2);_Put(b + 50,6,2);b[64] = 0x80;b[66] = 0x29;_Put(b + 67,0x16161616,4);
    memcpy(b + 71,"F256 DISK  FAT32   ",19);_Put(b + 510,0xAA55,2);
}

/**
 * @brief      Format a card : one FAT32 partition, with nothing in it.
 *
 * @param[in]  write      Writes a block. The last one is first.
 * @param[in]  megabytes  64 to 2047
 *
 * @return     false if there is no memory, or it couldn't be written.
 */
bool F256Format(BLOCKWRITER write,int megabytes) {
    uint8_t *b = calloc(1,BLOCK);
    if (b == NULL) return false;
    const uint32_t all = megabytes * 2048,size = all - PARTITION;
    int cluster = 1;
    while (size / (cluster * 2) > 70000) cluster *= 2;                              // (FAT32 has at least 65525 clusters.)
    const uint32_t perFAT = (256 * cluster + 2) / 2,fat = (size - RESERVED + perFAT - 1) / perFAT;
    const uint32_t data = RESERVED + fat * 2,clusters = (size - data) / cluster;
    bool ok = _WriteNew(write,all - 1,b);                                           // First, so it's all in one piece
    memcpy(b + 446,"\0\xFE\xFF\xFF\x0C\xFE\xFF\xFF",8);
    _Put(b + 454,PARTITION,4);_Put(b + 458,size,4);_Put(b + 510,0xAA55,2);
    ok = ok && _WriteNew(write,0,b);
    for (int copy = 0;copy < 2 && ok;copy++) {                                      // The boot block and FSINFO, twice
        _BootBlock(b,size,cluster,fat);ok = _WriteNew(write,PARTITION + copy * 6,b);
        _Put(b,0x41615252,4);_Put(b + 484,0x61417272,4);_Put(b + 488,clusters - 1,4);_Put(b + 492,3,4);_Put(b + 508,0xAA550000,4);
        ok = ok && _WriteNew(write,PARTITION + copy * 6 + 1,b);
        _Put(b + 508,0xAA550000,4);ok = ok && _WriteNew(write,PARTITION + copy * 6 + 2,b);
    }
    for (uint32_t i = 0;i < fat * 2 && ok;i++) {
        if (i % fat == 0) { _Put(b,0x0FFFFFF8,4);_Put(b + 4,0x0FFFFFFF,4);_Put(b + 8,0x0FFFFFFF,4); }
        ok = _WriteNew(write,PARTITION + RESERVED + i,b);
    }
    for (int i = 0;i < cluster && ok;i++) {                                         // The root directory, with its name
        if (i == 0) { memcpy(b,"F256 DISK  \x08",12);_Put(b + 24,0x21,2); }
        ok = _WriteNew(write,PARTITION + data + i,b);
    }
    free(b);
    return ok;
}

/**
 * @brief      Make a new, empty card.
 *
 * @param[in]  name       The image. It mustn't be there.
 * @param[in]  megabytes  64 to 2047
 *
 * @return     0, or a storage error
 */
int F256NewCard(const char *name,int megabytes) {
    char fileName[FS_MAXFILENAMESIZE * 2 + 1];
    if (megabytes < 64 || megabytes > 2047) return FSERR_SYSTEM;
    snprintf(fileName,sizeof(fileName),"%s",name);
    newFile = FSOpenMode(fileName,FSMODE_READ | FSMODE_WRITE | FSMODE_NEW);
    if (newFile < 0) return newFile;
    bool ok = F256Format(_WriteImage,megabytes);
    ok = FSClose(newFile) == 0 && ok;
    if (!ok) FSDelete(fileName);
    return ok ? 0 : FSERR_SYSTEM;
}
