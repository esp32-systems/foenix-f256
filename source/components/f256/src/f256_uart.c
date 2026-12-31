// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_uart.c
//      Purpose :   The serial port, a 16750, at $D630.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is the runtime's or the board's own serial port. Sending takes no time, unless there is no room
//      for it. What comes is taken each frame, when there is something, and each time it is looked at.
//

#include <string.h>
#include "f256_local.h"

#define QUEUE           (64)
#define CLOCK           (25175000)                                                  // Divided by 16, and then what it is told
#define DIVISOR_ON      (0x80)                                                      // In the line's control
#define LOOP            (0x10)                                                      // In the modem's

static uint8_t registers[8],divisor[2],fifoControl;
static uint8_t queue[QUEUE];
static int in = 0,count = 0;
static bool sentTold = true;                                                        // It has said that it can send more

static void _Put(uint8_t data) {
    if (count == QUEUE) return;
    queue[in] = data;in = (in + 1) % QUEUE;count++;
}

/**
 * @brief      What it wants to interrupt for : $04 something has come, $02 it can send, 1 nothing.
 */
static int _Reason(void) {
    if ((registers[1] & 1) && count != 0) return 4;
    if ((registers[1] & 2) && !sentTold) return 2;
    return 1;
}

static void _Update(void) { F256InterruptLevel(F256_INT_UART,_Reason() != 1); }

static void _Take(void) {
    while (count < QUEUE) {
        const int data = COMUartRead();
        if (data < 0) break;
        _Put(data);
    }
    _Update();
}

void F256UartFrame(void) { _Take(); }

void F256UartReset(void) {
    memset(registers,0,sizeof(registers));memset(divisor,0,2);
    fifoControl = 0;in = count = 0;sentTold = true;
}

/**
 * @brief      Tell the real one the speed, once there is one.
 */
static void _Setup(void) {
    const int n = divisor[0] | (divisor[1] << 8),c = registers[3];
    if (n == 0) return;
    COMUartSetup(CLOCK / 16 / n,5 + (c & 3),(c & 8) ? ((c & 0x10) ? 2 : 1) : 0);
}

uint8_t F256UartRead(int reg,bool peek) {
    const bool divided = (registers[3] & DIVISOR_ON) != 0;
    if (!peek && (reg == 0 || reg == 5) && !divided) _Take();
    switch (reg) {
        case 0: {
            if (divided) return divisor[0];
            if (count == 0) return 0;
            const uint8_t data = queue[(in + QUEUE - count) % QUEUE];
            if (!peek) { count--;_Update(); }
            return data;
        }
        case 1: return divided ? divisor[1] : registers[1];
        case 2: {
            const int reason = _Reason();
            if (reason == 2 && !peek) { sentTold = true;_Update(); }                // (Reading it is enough.)
            return reason | ((fifoControl & 1) ? 0xC0 : 0) | (fifoControl & 0x20);
        }
        case 5: return 0x60 | (count != 0 ? 1 : 0);                                 // It can always send.
        case 6:                                                                     // The other end is ready, or the
            if (registers[4] & LOOP) return ((registers[4] & 2) ? 0x10 : 0) | ((registers[4] & 1) ? 0x20 : 0) |
                                            ((registers[4] & 4) ? 0x40 : 0) | ((registers[4] & 8) ? 0x80 : 0);
            return 0xB0;                                                            // lines are joined to themselves.
    }
    return registers[reg];
}

void F256UartWrite(int reg,uint8_t data) {
    const bool divided = (registers[3] & DIVISOR_ON) != 0;
    if (divided && reg < 2) { divisor[reg] = data;return; }
    switch (reg) {
        case 0:
            if (registers[4] & LOOP) _Put(data); else COMUartWrite(data);
            sentTold = false;
            break;
        case 1:
            if ((data & 2) && !(registers[1] & 2)) sentTold = false;
            registers[1] = data & 15;
            break;
        case 2: fifoControl = data;if (data & 2) count = 0;
                break;
        case 3: registers[3] = data;if (divided && !(data & DIVISOR_ON)) _Setup();
                break;
        case 4: case 7: registers[reg] = data;break;
    }
    _Update();
}
