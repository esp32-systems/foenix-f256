// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_run.c
//      Purpose :   The F256 in real time : its speed, pausing, and what it is doing.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "f256_local.h"
#include "f256_video.h"
#include "sound_module.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#endif

#define SEEN_US         (16000)                                                     // Faster than real, a frame is only
                                                                                    // drawn this often.

#define LATE_US         (32000)                                                     // and this often when it is late

static int speed = 1;                                                               // Times real speed, 0 for flat out
static bool paused = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first.
static bool drawNext = false;                                                       // Whatever else, draw the next.
static uint64_t startTime = 0,ticksSince = 0;                                       // The next frame is due at the start + these.
static F256STATISTICS statistics;

/**
 * @brief      Start timing again from now, as the speed has changed or it was stopped.
 */
static void _StartAgain(void) {
    startTime = COMClockMicroseconds();ticksSince = 0;
}

/**
 * @brief      Set the speed.
 *
 * @param[in]  times  Times real speed, 0 for flat out
 */
void F256SetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > F256_MAX_SPEED) ? F256_MAX_SPEED : times;
    _StartAgain();
}

int F256GetSpeed(void) { return speed; }

/**
 * @brief      Stop the machine and its sound, or start them again.
 */
void F256Pause(bool on) {
    paused = on;framesLeft = 0;
    SNDMute(on);
    _StartAgain();
}

bool F256IsPaused(void) { return paused; }

/**
 * @brief      Run some frames, then pause.
 */
void F256RunFrames(uint32_t frames) {
    F256Pause(true);
    framesLeft = frames;
}

uint32_t F256FramesLeft(void) { return framesLeft; }

/**
 * @brief      Draw the next frame, even if there isn't time (for a picture of it).
 */
void F256DrawNextFrame(void) { drawNext = true;F256RedrawAll(); }

const F256STATISTICS *F256GetStatistics(void) { return &statistics; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did.
 */
bool KEEPINRAM(F256Update)(void) {
    static uint64_t lastDrawn = 0;
    if (paused && framesLeft == 0) return false;
    const uint64_t frameTime = F256_TO_US(F256_FRAME_CYCLES);
    uint64_t now = COMClockMicroseconds();
    bool draw = true;
    if (speed != 0) {
        uint64_t due = startTime + F256_TO_US(ticksSince) / speed;
        if (now < due) return false;
        if (now - due > frameTime * 10) { _StartAgain();due = now; }                // Far too late : start again from here.
        draw = now - due < frameTime;                                               // A frame late : don't draw this one, but
        if (now - lastDrawn >= LATE_US) draw = true;                                // always show some.
    }
    if (speed != 1) draw = now - lastDrawn >= SEEN_US;
    if (!F256VideoReady()) draw = false;                                              // The machine never waits for the picture
    if (drawNext) { drawNext = false;draw = true; }
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;                                                 // The debugger's screen is on the display :
    bool showing = DBGIsShowing();                                                  // don't draw over it, and draw everything
    if (showing) draw = false;                                                      // when it goes.
    if (wasShowing && !showing) F256RedrawAll();
    wasShowing = showing;
    #endif
    if (draw) {                                                                     // At other speeds count from when it was due,
        bool onTime = (speed != 1 && now - lastDrawn < SEEN_US * 2);                // or long frames are shown too seldom.
        lastDrawn = onTime ? lastDrawn + SEEN_US : now;
        statistics.drawn++;
    }
    const uint64_t clock = f256.clock >> f256.fast;
    F256RunFrame(draw);
    ticksSince += (f256.clock >> f256.fast) - clock;                                               // (It isn't always the same.)
    statistics.frames++;
    int taken = COMClockMicroseconds() - now;
    statistics.busy += taken;
    if (framesLeft != 0) framesLeft--;
    return true;
}

/**
 * @brief      Count cycles run (the machine calls this).
 */
void KEEPINRAM(F256CountCycles)(int cycles) { statistics.cycles += cycles; }
