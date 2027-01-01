// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_ps2.c
//      Purpose :   The two PS/2 queues, at $D640 : the F256Jr's keyboard, and a mouse.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What a keyboard or mouse sends is put in a queue, and there is an interrupt for each byte. They
//      also answer what is sent to them. Keys are sent as set 2, the codes that all PS/2 keyboards have.
//
//      The mouse only sends when it has been told to (command $F4), at most once each frame. It becomes one with a
//      wheel, which sends four bytes, when its rate is set to 200, 100 and then 80, as Microsoft's does.
//

#include <string.h>
#include "f256_local.h"

#define QUEUE           (64)                                                        // Bytes
#define ACKNOWLEDGE     (0xFA)
#define KEY_UP          (0xF0)
#define EXTENDED        (0x100)                                                     // It has $E0 before it.

typedef struct {
    uint8_t queue[QUEUE];
    int in,count;
    uint8_t command;                                                                // Waiting for what goes with it, or 0
    bool on;                                                                        // It has been told to send
    uint8_t rates[3];                                                               // The last three
    bool wheel;                                                                     // It has become one with a wheel
} PS2PORT;

static PS2PORT ports[2];                                                            // Keyboard, mouse
static uint8_t output = 0,control = 0;
static bool started = false;                                                        // The keyboard has been told to send
static int mouseX = 0,mouseY = 0,mouseWheel = 0;                                    // Moved, and not sent
static uint8_t mouseButtons = 0,sentButtons = 0;

//
//      USB codes to set 2 : from $04, then the control keys.
//
static const uint16_t codes[] = {
    0x1C,0x32,0x21,0x23,0x24,0x2B,0x34,0x33,0x43,0x3B,0x42,0x4B,0x3A,               // A to M
    0x31,0x44,0x4D,0x15,0x2D,0x1B,0x2C,0x3C,0x2A,0x1D,0x22,0x35,0x1A,               // N to Z
    0x16,0x1E,0x26,0x25,0x2E,0x36,0x3D,0x3E,0x46,0x45,                              // 1 to 0
    0x5A,0x76,0x66,0x0D,0x29,0x4E,0x55,0x54,0x5B,0x5D,0x5D,0x4C,0x52,0x0E,          // Return Esc Backspace Tab space -=[]\#;'`
    0x41,0x49,0x4A,0x58,                                                            // , . / CAPS
    0x05,0x06,0x04,0x0C,0x03,0x0B,0x83,0x0A,0x01,0x09,0x78,0x07,                    // F1 to F12
    EXTENDED | 0x7C,0x7E,0,                                                         // Print Screen, Scroll Lock, Pause
    EXTENDED | 0x70,EXTENDED | 0x6C,EXTENDED | 0x7D,EXTENDED | 0x71,EXTENDED | 0x69,EXTENDED | 0x7A, // Ins Home PgUp Del End PgDn
    EXTENDED | 0x74,EXTENDED | 0x6B,EXTENDED | 0x72,EXTENDED | 0x75,                // Right, left, down, up
    0x77,EXTENDED | 0x4A,0x7C,0x7B,0x79,EXTENDED | 0x5A,                            // The number pad : Num / * - + Enter
    0x69,0x72,0x7A,0x6B,0x73,0x74,0x6C,0x75,0x7D,0x70,0x71,0x61                     // 1 to 9, 0, ., and the key by Z
};
static const uint16_t controls[8] = {
    0x14,0x12,0x11,EXTENDED | 0x1F,EXTENDED | 0x14,0x59,EXTENDED | 0x11,EXTENDED | 0x27
};

static void _Send(int port,uint8_t data) {
    PS2PORT *p = &ports[port];
    if (p->count == QUEUE) return;                                                  // It is full : lost.
    p->queue[p->in] = data;p->in = (p->in + 1) % QUEUE;p->count++;
    F256Interrupt(port ? F256_INT_MOUSE : F256_INT_KEYBOARD);
}

/**
 * @brief      A key of a PS/2 keyboard.
 */
void F256PS2Key(uint8_t usb,bool isDown) {
    int code = 0;
    if (usb >= 0xE0 && usb < 0xE8) code = controls[usb - 0xE0];
    else if (usb >= 4 && usb - 4 < (int)(sizeof(codes) / sizeof(codes[0]))) code = codes[usb - 4];
    if (code == 0) return;
    if (code & EXTENDED) _Send(0,0xE0);
    if (!isDown) _Send(0,KEY_UP);
    _Send(0,code);
}

/**
 * @brief      The mouse has moved, or a button has changed.
 */
void F256MouseMoved(int dx,int dy,int wheel,uint8_t buttons) {
    mouseX += dx;mouseY += dy;mouseWheel += wheel;mouseButtons = buttons;
}

static int _Limit(int n) { return (n > 255) ? 255 : (n < -255) ? -255 : n; }

/**
 * @brief      Each frame : send what the mouse has done.
 */
void F256PS2Frame(void) {
    PS2PORT *p = &ports[1];
    if (!p->on) { mouseX = mouseY = mouseWheel = 0;return; }
    if ((mouseX | mouseY | mouseWheel) == 0 && mouseButtons == sentButtons) return;
    if (p->count > QUEUE - 8) return;
    const int x = _Limit(mouseX),y = _Limit(-mouseY);                               // (Up is more.)
    _Send(1,0x08 | (mouseButtons & 7) | (x < 0 ? 0x10 : 0) | (y < 0 ? 0x20 : 0));
    _Send(1,x);_Send(1,y);
    if (p->wheel) _Send(1,(uint8_t)-mouseWheel);
    mouseX -= x;mouseY += y;mouseWheel = 0;
    sentButtons = mouseButtons;
}

/**
 * @return     true once the kernel has set the keyboard going. It misses keys before that.
 */
bool F256PS2Started(void) { return started; }

/**
 * @brief      Something has been sent to one of them.
 */
static void _Command(int port,uint8_t data) {
    PS2PORT *p = &ports[port];
    if (port == 0 && (f256.model == F256_K || f256.model == F256_K2)) return;                               // The F256K hasn't one, so nothing answers.
    _Send(port,ACKNOWLEDGE);
    if (p->command != 0) {
        if (p->command == 0xF3 && port == 1) {                                      // Its rate
            p->rates[0] = p->rates[1];p->rates[1] = p->rates[2];p->rates[2] = data;
            if (p->rates[0] == 200 && p->rates[1] == 100 && p->rates[2] == 80) p->wheel = true;
        }
        p->command = 0;
        return;
    }
    switch (data) {
        case 0xFF:                                                                  // Reset : it says that it is well,
            p->on = port == 0;p->wheel = false;
            _Send(port,0xAA);
            if (port == 1) _Send(1,0);                                              // and a mouse what it is.
            break;
        case 0xF2:                                                                  // What are you ?
            if (port == 0) { _Send(0,0xAB);_Send(0,0x83); } else _Send(1,p->wheel ? 3 : 0);
            break;
        case 0xF4:  p->on = true;if (port == 0) started = true;
                    break;
        case 0xF5:  p->on = false;break;
        case 0xF3: case 0xE8: case 0xED: case 0xF0:                                 // These have another byte.
            if (data != 0xE8 || port == 1) p->command = data;
            break;
    }
}

void F256PS2Reset(void) {
    memset(ports,0,sizeof(ports));
    ports[0].on = true;output = control = 0;started = false;
    mouseX = mouseY = mouseWheel = 0;sentButtons = mouseButtons;
}

/**
 * @brief      Read a register.
 *
 * @param[in]  peek  Leave the queues as they are
 */
uint8_t F256PS2Read(int reg,bool peek) {
    switch (reg) {
        case 0: return control;
        case 1: return output;
        case 2: case 3: {
            PS2PORT *p = &ports[reg - 2];
            if (p->count == 0) return 0;
            const uint8_t data = p->queue[(p->in + QUEUE - p->count) % QUEUE];
            if (!peek) p->count--;
            return data;
        }
        case 4: return (ports[0].count == 0 ? 1 : 0) | (ports[1].count == 0 ? 2 : 0) | 0xA0;
        case 6: return ports[0].count;
        case 7: return ports[1].count;
    }
    return 0;
}

void F256PS2Write(int reg,uint8_t data) {
    if (reg == 1) output = data;
    if (reg != 0) return;
    const uint8_t on = data & ~control;                                             // Each is done as its bit goes on.
    control = data;
    if (on & 0x02) _Command(0,output);
    if (on & 0x08) _Command(1,output);
    if (on & 0x10) ports[0].count = 0;
    if (on & 0x20) ports[1].count = 0;
}
