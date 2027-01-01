// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_second.c
//      Purpose :   What only the F256K2 and Jr2 have : the optical keyboard, a second flash, the LCD
//      Date :      1st January 2027
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      $DD40   The LCD in the K2's case, which shows a picture when it starts. What is sent to it is taken, and
//              not shown.
//      $DD60   Another flash, by SPI, with the machine's name and pictures. Programs ask for up to 2K of it at a
//              time, and read that from a queue. It is empty here (all $FF), as in a machine that hasn't been
//              given one.
//      $DDC0   The K2's keyboard. Its keys are slow to read, so the FPGA does it. Each time that they change it
//              queues the whole keyboard : 16 bytes, two for each row, from port A's bit 0 to its bit 7. In the
//              first, bit 0 is the ninth column and bits 4 to 6 the row, and the second has the other eight. 1 is
//              a key that is down.
//
//      Where these are, and what they do, is from the MicroKernel : its k2_lcd, spi_flash and kbd_f256k2.
//

#include <string.h>
#include "f256_local.h"

#define LCD_CONTROL     (0x44)

#define FLASH_CONTROL   (0x60)
#define FLASH_SIZE      (0x62)                                                      // And how much is queued, when read
#define FLASH_QUEUE     (0x68)
#define FLASH_START     (0x01)
#define FLASH_EMPTY     (0x40)
#define FLASH_READ      (0x03)                                                      // The only command
#define FLASH_MOST      (2048)

#define KEYS_QUEUE      (0xC0)                                                      // Then whether it is empty, and its size
#define KEYS_EMPTY      (0x01)
#define SCAN            (16)                                                        // Bytes, for the whole keyboard
#define SCANS           (16)                                                        // The most that wait

static uint8_t lcdControl,flash[9];
static int flashQueued;
static uint8_t scans[SCAN * SCANS];                                                 // The first to be read is at the start.
static int scanSize,scanAt;                                                         // How much there is, and has been read

void F256SecondReset(void) {
    lcdControl = 0;memset(flash,0,sizeof(flash));flashQueued = 0;
    scanSize = scanAt = 0;
}

/**
 * @brief      The K2's keys have changed : queue all of them. If nobody has read the others, the last is changed
 *             instead, so that how they are now is never lost.
 *
 * @param[in]  rows    The columns that are down in each row, from port A's bit 7
 * @param[in]  extras  And the ninth
 */
void F256SecondKeys(const uint8_t *rows,const bool *extras) {
    const int done = scanAt / SCAN * SCAN;                                          // All of these have been read.
    memmove(scans,scans + done,scanSize - done);scanSize -= done;scanAt -= done;
    if (scanSize == SCAN * SCANS) scanSize -= SCAN;
    for (int i = 0;i < 8;i++) {
        scans[scanSize++] = (i << 4) | (extras[7 - i] ? 1 : 0);
        scans[scanSize++] = rows[7 - i];
    }
}

/**
 * @brief      Read $DD40 to $DDFF.
 *
 * @param[in]  reg   The low byte of its address
 * @param[in]  peek  Don't take anything from a queue.
 */
uint8_t F256SecondRead(int reg,bool peek) {
    const int keys = (f256.model == F256_K2) ? scanSize - scanAt : 0;
    switch (reg) {
        case LCD_CONTROL:       return lcdControl;
        case FLASH_CONTROL:     return (flash[0] & FLASH_START) | (flashQueued == 0 ? FLASH_EMPTY : 0); // Never busy
        case FLASH_SIZE:        return flashQueued;
        case FLASH_SIZE + 1:    return flashQueued >> 8;
        case FLASH_QUEUE:       if (flashQueued > 0 && !peek) flashQueued--;
                                return 0xFF;
        case KEYS_QUEUE:        if (keys == 0) return 0;
                                return peek ? scans[scanAt] : scans[scanAt++];
        case KEYS_QUEUE + 1:    return (keys == 0) ? KEYS_EMPTY : 0;                // (Bit 7 would be the other sort of keyboard.)
        case KEYS_QUEUE + 2:    return keys;
        case KEYS_QUEUE + 3:    return keys >> 8;
    }
    return 0;
}

void F256SecondWrite(int reg,uint8_t data) {
    if (reg == LCD_CONTROL) lcdControl = data;
    if (reg < FLASH_CONTROL || reg >= FLASH_QUEUE) return;
    const bool starts = reg == FLASH_CONTROL && (data & ~flash[0] & FLASH_START) != 0;
    flash[reg - FLASH_CONTROL] = data;
    if (!starts || flash[1] != FLASH_READ) return;
    flashQueued += flash[2] | (flash[3] << 8);
    if (flashQueued > FLASH_MOST) flashQueued = FLASH_MOST;
}
