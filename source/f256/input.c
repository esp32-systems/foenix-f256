// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   The keys the emulator keeps for itself, the pads, and the mouse.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "f256.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#endif

#define KEY_ESCAPE      (0x29)                                                      // USB codes
#define KEY_F12         (0x45)

#define ANY_CTRL        (0x11)                                                      // Modifiers' bits

static volatile bool resetWanted = false,turboWanted = false;

/**
 * @brief      A key has gone down or up (this is called from the keyboard's task). Print Screen is
 *             the menu. Ctrl-Escape resets, and Ctrl-F12 is turbo.
 */
static void _KeyChanged(uint8_t usbCode,uint8_t modifiers,bool isDown) {
    const bool ctrl = (modifiers & ANY_CTRL) != 0;
    if (isDown && usbCode == KEY_ESCAPE && ctrl) { resetWanted = true;return; }
    if (isDown && MENKey(usbCode)) return;
    #ifdef CPU_DEBUGGER
    if (isDown) DBGKeyPressed(usbCode);
    if (isDown && DBGIsStopped()) return;                                           // They are the debugger's.
    #endif
    if (isDown && usbCode == KEY_F12 && ctrl) { turboWanted = true;return; }
    F256KeyChanged(usbCode,isDown);
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

static int firstPad = 0;                                                            // The one that is player 1

void INPSetFirstPad(int n) { firstPad = n; }
int INPGetFirstPad(void) { return firstPad; }

static bool _Take(volatile bool *wanted) {
    const bool was = *wanted;
    if (was) *wanted = false;
    return was;
}

bool INPResetWanted(void) { return _Take(&resetWanted); }
bool INPTurboWanted(void) { return _Take(&turboWanted); }

static int _Directions(const HIDGAMEPAD *p,int up,int down,int left,int right) {
    return ((p->dy < 0) ? up : 0) | ((p->dy > 0) ? down : 0) | ((p->dx < 0) ? left : 0) | ((p->dx > 0) ? right : 0);
}

/**
 * @brief      A pad's buttons, as a SNES pad has them.
 */
static int _Pad(const HIDGAMEPAD *p) {
    if (p == NULL || !p->connected) return -1;
    return (p->b ? F256_PAD_B : 0) | (p->y ? F256_PAD_Y : 0) | (p->a ? F256_PAD_A : 0) | (p->x ? F256_PAD_X : 0) |
           ((p->buttons & HIDPAD_VIEW) ? F256_PAD_SELECT : 0) | ((p->buttons & HIDPAD_MENU) ? F256_PAD_START : 0) |
           ((p->buttons & HIDPAD_LB) ? F256_PAD_L : 0) | ((p->buttons & HIDPAD_RB) ? F256_PAD_R : 0) |
           _Directions(p,F256_PAD_UP,F256_PAD_DOWN,F256_PAD_LEFT,F256_PAD_RIGHT);
}

/**
 * @brief      The same pad as a joystick, with three buttons.
 */
static int _Joystick(const HIDGAMEPAD *p) {
    if (p == NULL || !p->connected) return 0;
    return ((p->a || p->x) ? F256_JOY_FIRE : 0) | (p->b ? F256_JOY_FIRE << 1 : 0) | (p->y ? F256_JOY_FIRE << 2 : 0) |
           _Directions(p,F256_JOY_UP,F256_JOY_DOWN,F256_JOY_LEFT,F256_JOY_RIGHT);
}

/**
 * @brief      Look at the pads and the mouse. Once a frame.
 */
void INPUpdate(void) {
    static int32_t lastX,lastY,lastWheel,lastButtons;
    static bool wasMouse = false,wasPad[F256_PADS];
    for (int i = 0;i < F256_PADS;i++) {
        const HIDGAMEPAD *p = HIDReadGamepad((i + firstPad) % F256_PADS);
        const bool isPad = p != NULL && p->connected;                               // (Without one, the control link's stays.)
        if (isPad || wasPad[i]) {
            F256SetPad(i,_Pad(p));
            if (i < F256_JOYSTICKS) F256SetJoystick(i,_Joystick(p));
        }
        wasPad[i] = isPad;
    }
    int32_t x,y,buttons;
    if (!HIDGetMouseMovement(&x,&y)) return;
    const int32_t wheel = HIDGetMouseWheel();
    HIDGetMouseStatus(NULL,NULL,&buttons);
    buttons = (buttons & 1) | ((buttons & 4) >> 1) | ((buttons & 2) << 1);      // Here 2 is the right one, and 4 the middle one.
    if (wasMouse && (x != lastX || y != lastY || wheel != lastWheel || buttons != lastButtons)) {
        F256MouseMoved(x - lastX,y - lastY,wheel - lastWheel,buttons);
    }
    wasMouse = true;
    lastX = x;lastY = y;lastWheel = wheel;lastButtons = buttons;
}
