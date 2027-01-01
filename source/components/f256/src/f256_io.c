// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_io.c
//      Purpose :   The first page of I/O, $C000 to $DFFF : which device, and the small ones.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The small ones are here : arithmetic, random numbers, the switches, the system's registers, the
//      serial bus (which has nothing on it), the 6522s' ports and the pads.
//

#include <string.h>
#include "f256_local.h"

#define IS_2X           (0x80)                                                      // In $D6A7
#define JOYSTICK_PINS   (0x7F)                                                      // The other is a column of the keyboard.

#define RESET_BIT       (0x80)                                                      // In $D6A0
#define CARD_NOT_THERE  (0x20)
#define DOTS            (4)                                                         // A cycle, at the usual speed

#define PAD_TRIGGER     (0x80)
#define PAD_DONE        (0x40)
#define PAD_SNES        (0x04)

static uint8_t sums[16];                                                            // What the arithmetic is given
static uint8_t systemRegisters[16];                                                 // $D6A0
static const uint8_t machineID[F256_MODELS] = { 0x12,0x02,0x11,0x22 };              // $D6A7
static uint8_t codec[3];
static uint8_t serialOut = 0;                                                       // The IEC bus
static uint8_t padControl = 0,padData[8];
static uint16_t randomNumber = 0xACE1,seed = 0;
static uint64_t randomTime = 0;                                                     // When it was last read, or given the seed
static uint8_t switches = 0;                                                        // 1 is on
static uint8_t sticks[F256_JOYSTICKS];
static int pads[F256_PADS] = { -1,-1,-1,-1 };

void F256SetSwitches(uint8_t on) { switches = on; }
uint8_t F256GetSwitches(void) { return switches; }
void F256SetJoystick(int n,int buttons) { sticks[n & 1] = buttons & JOYSTICK_PINS; }
void F256SetPad(int pad,int buttons) { pads[pad & 3] = buttons; }

// *******************************************************************************************
//
//                                      The 6522s' ports
//
// *******************************************************************************************

/**
 * @brief      Bring the 6522s' pins up to date : the joysticks, and the F256K's keyboard. That has its rows on the
 *             second's port A, and columns on its port B, but for one on the first's port B.
 */
void KEEPINRAM(F256KeyboardPort)(uint64_t now) {
    uint8_t rows = f256.via1.orA | ~f256.via1.ddrA,columns = f256.via1.orB | ~f256.via1.ddrB;
    bool extra = ((f256.via0.orB | ~f256.via0.ddrB) & 0x80) != 0;
    if (f256.model == F256_K) {
        F256KeyboardJoin(&rows,&columns,&extra);
        VIASetPortInputs(&f256.via1,VIA_PORT_A,rows,now);
        VIASetPortInputs(&f256.via1,VIA_PORT_B,columns,now);
    }
    VIASetPortInputs(&f256.via0,VIA_PORT_A,(uint8_t)~sticks[1],now);
    VIASetPortInputs(&f256.via0,VIA_PORT_B,(uint8_t)(~sticks[0] & JOYSTICK_PINS) | (extra ? 0x80 : 0),now);
}

//
//      Port A reads its pins, even those that are outputs, and a joystick's switch joins one to ground. The kernel has
//      them all as outputs, at 1, and reads the second joystick like that.
//
static uint8_t KEEPINRAM(_ReadVIA)(VIA *v,int reg,uint64_t now) {
    uint8_t data = VIARead(v,reg,now);
    if (v == &f256.via0 && (reg == VIA_ORA || reg == VIA_ORA_NH)) data &= ~sticks[1];
    F256UpdateInterrupts(now);
    return data;
}

static void KEEPINRAM(_WriteVIA)(VIA *v,int reg,uint8_t d,uint64_t now) {
    VIAWrite(v,reg,d,now);
    const bool isPort = reg == VIA_ORB || reg == VIA_DDRB || reg == VIA_ORA || reg == VIA_ORA_NH || reg == VIA_DDRA;
    if (isPort && f256.model == F256_K) F256KeyboardPort(now);
    if (v == &f256.via1 && isPort) return;
    F256UpdateInterrupts(now);
    if ((v->ier & 0x7F) != 0) F256StopCPU();                                        // One may be due sooner than was thought.
}

// *******************************************************************************************
//
//                                      Small devices
//
// *******************************************************************************************

static uint32_t _Sum(int at,int size) {
    uint32_t n = 0;
    while (size-- > 0) n = (n << 8) | sums[at + size];
    return n;
}

/**
 * @brief      The arithmetic : what is given to it is in $DE00 to $DE0F, and the answers above that.
 */
static uint8_t KEEPINRAM(_ReadSum)(int reg) {
    if (reg < 16) return sums[reg];
    if (reg >= 0x1C) return 0;
    uint32_t answer;
    if (reg < 0x14) answer = _Sum(0,2) * _Sum(2,2);
    else if (reg < 0x18) {
        const uint32_t by = _Sum(4,2),n = _Sum(6,2);
        answer = (by == 0) ? 0xFFFF | (n << 16) : (n / by) | ((n % by) << 16);      // (By 0, a divider gives all 1s.)
    } else answer = _Sum(8,4) + _Sum(12,4);
    return answer >> ((reg & 3) * 8);
}

/**
 * @brief      The next random number : 16 bits shifted, with some of them back in at the top.
 */
static void _NextRandom(void) {
    const int in = (randomNumber ^ (randomNumber >> 2) ^ (randomNumber >> 3) ^ (randomNumber >> 5)) & 1;
    randomNumber = (randomNumber >> 1) | (in << 15);
}

/**
 * @brief      The system's registers, $D6A0 to $D6AF. The last nine say what it is.
 */
static uint8_t _ReadSystem(int reg,uint64_t now,bool peek) {
    static const uint8_t version[7] = { '0',0x00,0x14,0x00,0x01,0x00,0x00 };
    switch (reg) {
        case 0:     return (systemRegisters[0] & 0x1F) | (F256CardThere() ? 0 : CARD_NOT_THERE);
        case 4:     if (!peek && (systemRegisters[6] & 1)) {                    // It is going on all the time.
                        for (int i = 1 + (int)((now - randomTime) & 15);i > 0;i--) _NextRandom();
                        randomTime = now;
                    }
                    return randomNumber;
        case 5:     return randomNumber >> 8;
        case 6:     return 0x80;                                                    // It is ready.
        case 7:     return machineID[f256.model] | (f256.fast ? IS_2X : 0);
        case 8:     return 'B';
    }
    return (reg >= 9) ? version[reg - 9] : systemRegisters[reg];
}

static void _WriteSystem(int reg,uint8_t d,uint64_t now) {
    const uint8_t was = systemRegisters[reg];
    systemRegisters[reg] = d;
    if (reg == 4) seed = (seed & 0xFF00) | d;
    if (reg == 5) seed = (seed & 0xFF) | (d << 8);
    if (reg == 6 && (d & 2)) { randomNumber = (seed != 0) ? seed : 1;randomTime = now; }
    if (reg < 2) F256SoundSystem(systemRegisters[0],systemRegisters[1],now);
    if (reg == 0 && (was & RESET_BIT) && !(d & RESET_BIT) && systemRegisters[2] == 0xDE && systemRegisters[3] == 0xAD) {
        f256.resetWanted = true;F256StopCPU();
    }
}

/**
 * @brief      The pads are read when the trigger goes on, and are ready at once.
 */
static void _WritePad(int reg,uint8_t d) {
    if (reg != 0) return;
    if ((d & ~padControl & PAD_TRIGGER) && (d & 1)) {
        for (int i = 0;i < F256_PADS;i++) {
            const int b = (pads[i] < 0) ? 0 : pads[i];
            if (d & PAD_SNES) { padData[i * 2] = ~(b >> 8);padData[i * 2 + 1] = ~(b >> 4) & 15; }
            else {                                                                  // A NES pad's A is a SNES's B.
                padData[i * 2] = ~(((b & F256_PAD_B) ? 0x80 : 0) | ((b & F256_PAD_Y) ? 0x40 : 0) | ((b >> 8) & 0x3F));
                padData[i * 2 + 1] = 0xFF;
            }
        }
    }
    padControl = d;
}

static uint8_t _ReadPad(int reg) {
    if (reg == 0) return padControl | ((padControl & PAD_TRIGGER) ? PAD_DONE : 0);
    return (reg >= 4 && reg < 12) ? padData[reg - 4] : 0;
}

/**
 * @brief      The serial bus : what the F256 itself does to it. The lines are pulled up.
 */
static uint8_t _ReadSerial(int reg) {
    if (reg == 1) return serialOut;
    return (reg == 0) ? (serialOut & 0x93) | 0x6C : 0;
}

// *******************************************************************************************
//
//                                          Everything
//
// *******************************************************************************************

/**
 * @brief      Where the beam is on its line, in dots.
 */
static int _Column(uint64_t now) { return (int)(((now - f256.lineStart) * DOTS) >> f256.fast) % 800; }

/**
 * @brief      Those that aren't used by many programs, or often.
 */
static uint8_t _ReadOther(uint16_t a,uint64_t now,bool peek) {
    if (a < 0xD620) return F256SoundRead(a,now);
    switch ((a >> 4) & 0xFF) {
        case 0x62:  return (a & 15) < 2 ? codec[a & 3] : 0;                         // Never busy
        case 0x63:  return F256UartRead(a & 7,peek);
        case 0x64:  return F256PS2Read(a & 15,peek);
        case 0x65:  return F256TimerRead(a & 15,now);
        case 0x66:  return F256InterruptRead(a & 15);
        case 0x67:  return ~switches;
        case 0x68:  return _ReadSerial(a & 15);
        case 0x69:  return (peek && (a & 15) == 13) ? 0 : F256ClockRead(a & 15);
        case 0x6A:  return _ReadSystem(a & 15,now,peek);
        case 0x88:  return _ReadPad(a & 15);
    }
    return 0;
}

/**
 * @brief      Read I/O page 0.
 */
uint8_t KEEPINRAM(F256ReadIO)(uint16_t a,uint64_t now) {
    if (TVIsMine(a)) return TVRead(a,_Column(now));
    switch (a >> 8) {
        case 0xDC:  return _ReadVIA(&f256.via0,a & 15,now);
        case 0xDB:  return (f256.model == F256_K) ? _ReadVIA(&f256.via1,a & 15,now) : 0;
        case 0xDD:  if (!f256.second || (a & 0xF0) == 0) return F256CardRead(0,a & 0xFF);
                    return ((a & 0xF0) == 0x20) ? F256CardRead(1,a & 15) : F256SecondRead(a & 0xFF,false);
        case 0xDE:  return _ReadSum(a & 0xFF);
        case 0xDF:  return F256DMARead(a & 0xFF);
    }
    return _ReadOther(a,now,false);
}

/**
 * @brief      The same, for the debugger : it doesn't take anything from a queue, or clear an interrupt.
 */
uint8_t F256PeekIO(uint16_t a) {
    if (TVIsMine(a)) return TVRead(a,0);
    switch (a >> 8) {
        case 0xDC: case 0xDB: {
            VIA copy = ((a >> 8) == 0xDC) ? f256.via0 : f256.via1;
            return VIARead(&copy,a & 15,f256.clock);
        }
        case 0xDD:  return (f256.second && (a & 0xFF) >= 0x40) ? F256SecondRead(a & 0xFF,true) : 0;
        case 0xDE:  return _ReadSum(a & 0xFF);
        case 0xDF:  return F256DMARead(a & 0xFF);
    }
    return _ReadOther(a,f256.clock,true);
}

/**
 * @brief      Write I/O page 0.
 */
void KEEPINRAM(F256WriteIO)(uint16_t a,uint8_t d,uint64_t now) {
    if (TVIsMine(a)) { TVWrite(0,a,d);return; }
    if (a < 0xD620) { F256SoundWrite(a,d,now);return; }
    switch (a >> 8) {
        case 0xDC:  _WriteVIA(&f256.via0,a & 15,d,now);return;
        case 0xDB:  if (f256.model == F256_K) _WriteVIA(&f256.via1,a & 15,d,now);
                    return;
        case 0xDD:  if (!f256.second || (a & 0xF0) == 0) F256CardWrite(0,a & 0xFF,d);
                    else if ((a & 0xF0) == 0x20) F256CardWrite(1,a & 15,d); else F256SecondWrite(a & 0xFF,d);
                    return;
        case 0xDE:  if ((a & 0xFF) < 16) sums[a & 15] = d;
                    return;
        case 0xDF:  if ((a & 0xFF) < 32) F256DMAWrite(a & 0xFF,d);
                    return;
        case 0xD8:  if (a >= 0xD880 && a < 0xD890) _WritePad(a & 15,d);
                    return;
        case 0xD6:  break;
        default:    return;
    }
    switch ((a >> 4) & 15) {
        case 0x2:   if ((a & 15) < 2) codec[a & 3] = d;
                    break;
        case 0x3:   F256UartWrite(a & 7,d);break;
        case 0x4:   F256PS2Write(a & 15,d);break;
        case 0x5:   F256TimerWrite(a & 15,d,now);break;
        case 0x6:   F256InterruptWrite(a & 15,d);break;
        case 0x8:   if ((a & 15) == 1) serialOut = d;
                    break;
        case 0x9:   F256ClockWrite(a & 15,d,now);break;
        case 0xA:   _WriteSystem(a & 15,d,now);break;
    }
}

void F256IOReset(void) {
    F256InterruptReset();
    VIAReset(&f256.via0,f256.clock);VIAReset(&f256.via1,f256.clock);
    memset(systemRegisters,0,sizeof(systemRegisters));memset(sums,0,sizeof(sums));
    padControl = serialOut = 0;memset(padData,0xFF,sizeof(padData));
    TVReset();F256SoundReset();F256TimerReset(f256.clock);F256DMAReset();F256ClockReset(f256.clock);
    F256PS2Reset();F256UartReset();F256SecondReset();F256KeyboardReset();
    F256KeyboardPort(f256.clock);
}
