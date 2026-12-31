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
//      On the PC it can be a directory instead of an image : f256_folder.c makes the blocks of it.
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

static int32_t image = -1;
static bool folder = false;                                                         // It is a directory
static uint8_t control = 0,received = 0xFF;                                         // The registers
static uint32_t blocks = 0;                                                         // How big it is
static char imageName[FS_MAXFILENAMESIZE * 2 + 1] = "";
static uint8_t *cache = NULL;
static int32_t cacheAt = -1;                                                        // The first block in it

static uint8_t command[6];
static int commandSize = 0;
static uint8_t answer[BLOCK + 24];                                                  // To be sent
static int answerSize = 0,answerAt = 0;
static bool idle = true,application = false;                                        // application : CMD55, so ACMD next
static bool readingOn = false;                                                      // CMD18 : block after block
static uint32_t block = 0;                                                          // Being read or written
static enum { NO_WRITE,WAIT_TOKEN,WRITING } writeState = NO_WRITE;
static uint8_t written[BLOCK + 2];
static int writtenSize = 0,syncIn = 0;

// *******************************************************************************************
//
//                                          The file
//
// *******************************************************************************************

static bool _ReadBlock(uint32_t n,uint8_t *data) {
    const int32_t first = n - n % CACHE;
    if (n >= blocks) return false;
    if (folder) return F256FolderRead(n,data);
    if (cacheAt != first) {
        cacheAt = -1;
        const int wanted = (blocks - first < CACHE) ? blocks - first : CACHE;
        if (FSSeek(image,first * BLOCK) != 0 || FSRead(image,cache,wanted * BLOCK) != wanted * BLOCK) return false;
        cacheAt = first;
    }
    memcpy(data,cache + (n % CACHE) * BLOCK,BLOCK);
    return true;
}

static bool _WriteBlock(uint32_t n,uint8_t *data) {
    if (n >= blocks) return false;
    if (folder) { syncIn = SYNC_FRAMES;return F256FolderWrite(n,data); }
    if (cacheAt == (int32_t)(n - n % CACHE)) memcpy(cache + (n % CACHE) * BLOCK,data,BLOCK);
    syncIn = SYNC_FRAMES;
    return FSSeek(image,n * BLOCK) == 0 && FSWrite(image,data,BLOCK) == BLOCK;
}

// *******************************************************************************************
//
//                                          The card
//
// *******************************************************************************************

static void _Answer(uint8_t data) { if (answerSize < (int)sizeof(answer)) answer[answerSize++] = data; }

/**
 * @brief      Send a block of data : the token, it, and a CRC.
 */
static void _AnswerData(const uint8_t *data,int size) {
    if (answerSize + size + 4 > (int)sizeof(answer)) return;
    _Answer(0xFF);_Answer(TOKEN);
    memcpy(answer + answerSize,data,size);answerSize += size;
    _Answer(0xFF);_Answer(0xFF);
}

static void _AnswerBlock(void) {
    uint8_t data[BLOCK];
    if (_ReadBlock(block,data)) _AnswerData(data,BLOCK); else { _Answer(0xFF);_Answer(0x08);readingOn = false; }
}

/**
 * @brief      CMD9 : how big it is, and what it can do. As an SDHC card's.
 */
static void _AnswerCSD(void) {
    const uint32_t size = blocks / 1024 - 1;
    const uint8_t csd[16] = { 0x40,0x0E,0x00,0x32,0x5B,0x59,0x00,(size >> 16) & 0x3F,size >> 8,size,0x7F,0x80,0x0A,0x40,0x00,0x01 };
    _AnswerData(csd,16);
}

/**
 * @brief      All six bytes of a command are here.
 */
static void _Command(void) {
    const int number = command[0] & 0x3F;
    const uint32_t value = ((uint32_t)command[1] << 24) | (command[2] << 16) | (command[3] << 8) | command[4];
    const bool isApplication = application;
    answerSize = answerAt = 0;readingOn = application = false;writeState = NO_WRITE;
    _Answer(0xFF);                                                                  // It answers a byte later
    if (isApplication && number == 41) { idle = false;_Answer(0);return; }          // (It starts at once.)
    switch(number) {
        case 0:     idle = true;_Answer(1);return;
        case 8:     _Answer(idle);_Answer(0);_Answer(0);_Answer(command[3] & 15);_Answer(command[4]);return;
        case 55:    application = true;_Answer(idle);return;
        case 58:    _Answer(idle);_Answer(idle ? 0x40 : 0xC0);_Answer(0xFF);_Answer(0x80);_Answer(0);return;
        case 59:                                                                    // CRCs on or off
        case 16:    _Answer(idle);return;                                           // The size of a block, which is fixed
    }
    if (idle) { _Answer(5);return; }                                                // Not until it has started
    block = value;
    switch(number) {
        case 9:     _Answer(0);_AnswerCSD();return;
        case 10:    _Answer(0);_AnswerData((const uint8_t *)"\1XXF256SD\x10\0\0\0\1\1\x8C\1",16);return;
        case 12:    _Answer(0);return;
        case 13:    _Answer(0);_Answer(0);return;
        case 17:    if (value >= blocks) _Answer(0x40); else { _Answer(0);_AnswerBlock(); }
                    return;
        case 18:    if (value >= blocks) _Answer(0x40); else { _Answer(0);readingOn = true;_AnswerBlock(); }
                    return;
        case 24:    _Answer(value >= blocks ? 0x40 : 0);
                    if (value < blocks) writeState = WAIT_TOKEN;
                    return;
    }
    _Answer(4);                                                                     // Not one it knows
}

/**
 * @brief      Send a byte to the card, and have one back.
 */
static uint8_t _Transfer(uint8_t data) {
    if (writeState == WAIT_TOKEN && answerAt == answerSize && data == TOKEN) {
        writeState = WRITING;writtenSize = 0;
        return 0xFF;
    }
    if (writeState == WRITING) {
        written[writtenSize++] = data;
        if (writtenSize == sizeof(written)) {
            writeState = NO_WRITE;answerSize = answerAt = 0;
            _Answer(_WriteBlock(block,written) ? 0xE5 : 0xED);                      // Accepted, or an error
        }
        return 0xFF;
    }
    if (commandSize > 0 || (data & 0xC0) == 0x40) {                                 // A command starts 01.
        command[commandSize++] = data;
        if (commandSize == 6) { commandSize = 0;_Command(); }
        return 0xFF;
    }
    if (answerAt == answerSize && readingOn) { answerSize = answerAt = 0;block++;_AnswerBlock(); }
    return (answerAt < answerSize) ? answer[answerAt++] : 0xFF;
}

static void _Select(void) {
    commandSize = answerSize = answerAt = 0;writeState = NO_WRITE;readingOn = false;
}

//
//      The registers : control (bit 0 selects the card, and bit 7 is busy, which it never is), and data.
//
uint8_t F256CardRead(int reg) { return (reg == 0) ? control & 3 : (reg == 1) ? received : 0; }

void F256CardWrite(int reg,uint8_t data) {
    if (reg == 0) {
        if ((control ^ data) & 1) _Select();
        control = data;
    } else if (reg == 1) received = ((control & 1) && F256CardThere()) ? _Transfer(data) : 0xFF;
}

bool F256CardThere(void) { return image >= 0 || folder; }

// *******************************************************************************************
//
//                                      Cards in and out
//
// *******************************************************************************************

/**
 * @brief      Take the card out.
 */
void F256EjectCard(void) {
    if (image >= 0) FSClose(image);
    if (folder) F256FolderClose();
    if (F256CardThere()) F256Interrupt(F256_INT_CARD);
    image = -1;folder = false;imageName[0] = '\0';syncIn = 0;
}

/**
 * @brief      Put a card in.
 *
 * @param[in]  name  An image, on the storage
 *
 * @return     false if it can't be read.
 */
bool F256InsertCard(const char *name) {
    F256EjectCard();
    if (cache == NULL && (cache = malloc(BLOCK * CACHE)) == NULL) return false;
    snprintf(imageName,sizeof(imageName),"%s",name);
    image = FSOpenMode(imageName,FSMODE_READ | FSMODE_WRITE);
    if (image < 0) { imageName[0] = '\0';return false; }
    blocks = (uint32_t)FSSize(image) / BLOCK;
    FSFastSeek(image);
    cacheAt = -1;idle = true;application = false;
    _Select();
    F256Interrupt(F256_INT_CARD);
    return true;
}

/**
 * @brief      Put a card in that is made from a directory (on the PC). What is written to it goes back there.
 *
 * @return     false if it can't be done.
 */
bool F256InsertDirectory(const char *name) {
    F256EjectCard();
    if (!F256FolderOpen(name,&blocks)) return false;
    snprintf(imageName,sizeof(imageName),"%s",name);
    folder = true;idle = true;application = false;
    _Select();
    F256Interrupt(F256_INT_CARD);
    return true;
}

bool F256IsDirectoryCard(void) { return folder; }

const char *F256GetCard(void) { return imageName; }

/**
 * @brief      Each frame : a while after the last write, make sure it is all there.
 */
void F256CardFrame(void) {
    if (syncIn != 0 && --syncIn == 0) { if (folder) F256FolderSync(); else FSSync(image); }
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
