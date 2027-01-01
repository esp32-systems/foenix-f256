// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_machine.c
//      Purpose :   The F256 : starting it, and running a frame.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A line is 200 cycles, and there are 525 of them, or 449 at 70Hz. The CPU is run up to the end of each,
//      less what it went over by last time. A run is shorter if a timer is due to interrupt before then. In
//      the vertical blank the DMA has the line instead, if it has something to do.
//

#include "f256_local.h"
#include "f256_video.h"
#include "tinyvicky_draw.h"
#include "cpu65816.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#define EXECUTE(cycles)     DBGExecute(cycles)
#else
#define EXECUTE(cycles)     (f256.c816 ? C816Execute(cycles) : C02Execute(cycles))
#endif

F256MACHINE f256;
static uint64_t lineEnd;                                                            // When this line will be over
static F256MODEL wantedModel = F256_K;                                              // From the next reset
static F256CORE wantedCore = F256_USUAL_CORE;

/**
 * @brief      Start the machine, with memory but nothing in the flash.
 *
 * @return     false if there isn't enough memory.
 */
bool F256Initialise(void) {
    if (!F256MemoryInitialise() || !TVInitialise() || !F256VideoInitialise() || !F256SoundInitialise()) return false;
    return true;
}

void F256Close(void) {
    F256StopRecording();
    F256EjectCard();
    F256InsertSecondCard("");
}

void F256SetModel(F256MODEL model) { wantedModel = model; }
F256MODEL F256GetModel(void) { return wantedModel; }
void F256SetCore(F256CORE core) { wantedCore = core; }
F256CORE F256GetCore(void) { return wantedCore; }
bool F256IsSecond(void) { return f256.second; }

const char *F256GetModelName(F256MODEL model) {
    static const char *const names[F256_MODELS] = { "F256K","F256Jr","F256K2","F256Jr2" };
    return names[model];
}

/**
 * @brief      Become the model that is wanted. Time is in the CPU's cycles, so it changes too if they do.
 */
static void _SetModel(void) {
    f256.model = wantedModel;f256.second = wantedModel == F256_K2 || wantedModel == F256_JR2;
    const int fast = (wantedCore == F256_USUAL_CORE) ? f256.second : wantedCore == F256_CORE_2X;
    f256.clock = (f256.clock >> f256.fast) << fast;
    f256.fast = fast;
    TVDrawSetMemory(F256Physical(),f256.second ? F256_RAM_SIZE_2 : F256_RAM_SIZE);
}

/**
 * @brief      Reset it.
 *
 * @param[in]  hard  As if turned off and on : memory is cleared.
 */
void F256Reset(bool hard) {
    f256.clock = lineEnd;
    f256.resetWanted = false;
    _SetModel();
    f256.runEnd = f256.lineStart = lineEnd = f256.clock;
    F256IOReset();
    F256MemoryReset(hard);
    F256CPUReset();
    #ifdef CPU_DEBUGGER
    DBGSetC816(f256.c816);
    DBGAfterReset();
    #endif
    F256UpdateInterrupts(f256.clock);
    F256TypeReset();
}

uint32_t F256GetFrameCount(void) { return f256.frames; }

/**
 * @brief      Run the CPU to the end of the line.
 *
 * @param[in]  blank  This is in the vertical blank
 */
static void KEEPINRAM(_RunLine)(bool blank) {
    while (f256.clock < lineEnd) {
        uint32_t cycles = lineEnd - f256.clock;
        if (blank && __builtin_expect(F256DMAWaiting(),0)) {
            f256.clock += F256DMARun(cycles);
            f256.runEnd = f256.clock;
            continue;
        }
        F256UpdateInterrupts(f256.clock);
        const uint32_t next = F256NextInterrupt(f256.clock);
        if (next < cycles) cycles = next;
        f256.runEnd = f256.clock + cycles;
        f256.clock += EXECUTE(cycles);
        if (__builtin_expect(f256.resetWanted,0)) F256Reset(false);
        if (!COMAppRunning()) return;
    }
}

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  Draw it as well
 */
void KEEPINRAM(F256RunFrame)(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    const uint64_t start = f256.clock;
    F256TypeFrame();
    F256PS2Frame();
    F256KeyboardFrame();
    F256KeyboardPort(f256.clock);
    F256CardFrame();
    F256ClockFrame();
    F256UartFrame();
    TVFrame();
    F256VideoStartFrame(draw);
    const int lines = TVLines(),shown = TVShownLines();
    for (int line = 0;line < lines;line++) {
        f256.lineStart = lineEnd;
        lineEnd += F256_LINE_CYCLES << f256.fast;
        if (TVStartLine(line)) F256Interrupt(F256_INT_LINE);
        if (line == shown) { F256Interrupt(F256_INT_FRAME);F256TimerFrame(); }
        _RunLine(line >= shown);
        if (line < shown) F256VideoEndLine(line);
        F256SoundLine();
    }
    F256VideoEndFrame();
    F256SoundFrame();
    f256.frames++;
    if (f256.clock > start) F256CountCycles(f256.clock - start);                    // (A reset may have changed its speed.)
}
