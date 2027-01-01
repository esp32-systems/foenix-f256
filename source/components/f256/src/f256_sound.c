// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_sound.c
//      Purpose :   The sound : two PSGs, two SIDs, the OPL3 and the F256Jr's buzzer.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The CPU's writes go in a queue, each with its time. The sound task takes them out a little later,
//      making the sound up to each. So the machine can run a frame as quickly as it likes, and what it
//      did is still heard at the right moments. The SIDs have a queue of their own, in their component,
//      whose times are in their clock.
//
//      The sound is a few milliseconds behind the least that the machine gets ahead. It is kept there by
//      counting very slightly more or fewer of the machine's cycles in each block than there are.
//
//      A PSG is averaged over each of the output's samples. The OPL3 has its own rate, 49,716 samples a
//      second, and each of the output's is between two of those.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdatomic.h>
#include "f256_local.h"
#include "sound_module.h"
#include "sid_module.h"
#include "sn76489_module.h"
#include "opl3_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define OUTPUT_RATE     (48000)
#define SID_CLOCK_HERE  (1022714)
#define EVENTS          (8192)                                                      // A power of 2
#define BLOCK           (240)                                                       // The most made at once

#define NOW             (f256.clock >> f256.fast)                                   // In the usual clock, which all sound is
#define MS(n)           ((n) * (F256_CLOCK / 1000))
#define NEAREST         MS(3)                                                       // It should be this far behind, at least
#define FURTHEST        MS(100)                                                     // More than this and some is missed out
#define WATCHED         (64)                                                        // Blocks, each time that is looked at
#define MOST_CHANGE     (125)                                                       // In a block, of 31,469 : 0.4%
//
//      How loud each is. The board has a mixer for it, whose settings aren't given.
//
#define PSG_GAIN        (1)                                                         // Of 16380
#define OPL_GAIN        (1)
#define BUZZER_LEVEL    (6000)

enum { WRITE_LEFT,WRITE_RIGHT,WRITE_OPL,WRITE_OPL_HIGH,WRITE_MIXING,WRITE_BUZZER,RESET_ALL }; // What an event is

typedef struct {
    uint32_t time;                                                                  // The low part of the clock
    uint8_t what,reg,data;
} EVENT;

static EVENT *events = NULL;
static atomic_uint eventIn,eventOut;                                                // Counts, not places
static atomic_flag making = ATOMIC_FLAG_INIT;                                       // One at a time does the sound
static volatile uint32_t machineTime = 0;                                           // Its clock, the low part

static uint64_t soundTime = 0;                                                      // Where the sound has got to
static uint64_t part = 0;                                                           // of a cycle, in OUTPUT_RATEths
static PSG psgs[2];
static uint32_t psgPart = 0;
static bool psgStereo = false,buzzer = false;
static int buzzerLevel = 0;
static int16_t opl[2][2];                                                           // The last two of its samples
static uint32_t oplPart = 0;
static uint8_t oplRegister = 0,oplHigh = 0;                                         // What the CPU has chosen, for each half
static bool oplSecond = false;

static bool is8580 = false;
static uint8_t mixingNow = 0xFF;                                                    // $D6A1, as it was last

static FILE *recording = NULL;                                                      // A .wav
static uint32_t recorded = 0;                                                       // Bytes in it

/**
 * @brief      A time in the SIDs' clock.
 */
static int64_t _SIDTime(uint64_t now) {
    return (now / F256_CLOCK) * SID_CLOCK_HERE + (now % F256_CLOCK) * SID_CLOCK_HERE / F256_CLOCK;
}

/**
 * @brief      Both SIDs on both sides, or one on each.
 */
static void _SetSIDs(bool stereo) {
    const SIDCHIP left = { 0xD400,is8580,stereo ? 255 : 180,stereo ? 0 : 180 },right = { 0xD500,is8580,stereo ? 0 : 180,stereo ? 255 : 180 };
    SIDSetChip(0,&left);SIDSetChip(1,&right);
}

void F256SetSID8580(bool on) { is8580 = on;_SetSIDs((mixingNow & 8) != 0); }
bool F256IsSID8580(void) { return is8580; }

bool F256SoundInitialise(void) {
    #ifdef RUNTIME
    events = malloc(EVENTS * sizeof(EVENT));
    #else
    events = heap_caps_malloc(EVENTS * sizeof(EVENT),MALLOC_CAP_SPIRAM);
    #endif
    if (events == NULL || !OPL3Initialise() || !SIDInitialise(OUTPUT_RATE)) return false;
    SIDSetClock(SID_CLOCK_HERE);
    _SetSIDs(false);
    PSGReset(&psgs[0]);PSGReset(&psgs[1]);
    SNDSetSource(F256MakeSound);
    return true;
}

//
//      Take the sound for ourselves.
//
static void KEEPINRAM(_Lock)(void) { while (atomic_flag_test_and_set_explicit(&making,memory_order_acquire)) {} }
static void KEEPINRAM(_Unlock)(void) { atomic_flag_clear_explicit(&making,memory_order_release); }

// *******************************************************************************************
//
//                                  What the sound task does
//
// *******************************************************************************************

static void KEEPINRAM(_Do)(const EVENT *e) {
    switch (e->what) {
        case WRITE_LEFT:        PSGWrite(&psgs[0],e->data);break;
        case WRITE_RIGHT:       PSGWrite(&psgs[1],e->data);break;
        case WRITE_OPL:         OPL3Write(e->reg,e->data);break;
        case WRITE_OPL_HIGH:    OPL3Write(0x100 | e->reg,e->data);break;
        case WRITE_MIXING:      psgStereo = (e->data & 4) != 0;break;
        case WRITE_BUZZER:      buzzer = e->data != 0;break;
        case RESET_ALL:         PSGReset(&psgs[0]);PSGReset(&psgs[1]);OPL3Reset();psgStereo = buzzer = false;break;
    }
}

/**
 * @brief      Do what was queued for up to a time.
 */
static inline __attribute__((always_inline)) void _DoUntil(uint32_t time) {
    unsigned out = atomic_load_explicit(&eventOut,memory_order_relaxed);
    const unsigned in = atomic_load_explicit(&eventIn,memory_order_acquire);
    if (out == in) return;
    while (out != in && (int32_t)(events[out & (EVENTS - 1)].time - time) <= 0) _Do(&events[out++ & (EVENTS - 1)]);
    atomic_store_explicit(&eventOut,out,memory_order_release);
}

/**
 * @brief      One of the output's samples of the OPL3.
 */
static inline __attribute__((always_inline)) void _MakeOPL(int *left,int *right) {
    oplPart += (uint32_t)((uint64_t)OPL3_CLOCK * 65536 / OPL3_CLOCKS / OUTPUT_RATE);
    while (oplPart >= 65536) {
        opl[0][0] = opl[1][0];opl[0][1] = opl[1][1];
        OPL3Make(opl[1],1);
        oplPart -= 65536;
    }
    *left += (opl[0][0] + (((opl[1][0] - opl[0][0]) * (int)(oplPart >> 8)) >> 8)) * OPL_GAIN;
    *right += (opl[0][1] + (((opl[1][1] - opl[0][1]) * (int)(oplPart >> 8)) >> 8)) * OPL_GAIN;
}

static inline __attribute__((always_inline)) int16_t _Clamp(int32_t v) { return (v > 32767) ? 32767 : (v < -32768) ? -32768 : v; }

/**
 * @brief      Add a block of the PSGs, the OPL3 and the buzzer to what the SIDs have made.
 *
 * @param      stereo  Here
 * @param[in]  cycles  What they are of the machine's time
 * @param[in]  hold    The machine hasn't got that far : the sound goes on as it is, and time doesn't.
 */
static void KEEPINRAM(_MakeBlock)(int16_t *stereo,int frames,uint32_t cycles,bool hold) {
    const uint64_t start = soundTime;
    const bool noOPL = OPL3IsSilent() && atomic_load(&eventIn) == atomic_load(&eventOut);
    for (int i = 0;i < frames;i++,stereo += 2) {
        if (!hold) _DoUntil((uint32_t)(start + (uint64_t)cycles * i / frames));
        psgPart += (uint32_t)((uint64_t)PSG_CLOCK * 65536 / PSG_CLOCKS_A_STEP / OUTPUT_RATE);
        const int steps = psgPart >> 16;
        psgPart &= 0xFFFF;
        const int a = PSGMake(&psgs[0],steps) * PSG_GAIN,b = PSGMake(&psgs[1],steps) * PSG_GAIN;
        buzzerLevel += ((buzzer ? BUZZER_LEVEL : 0) - buzzerLevel) / 4;
        int left = stereo[0] + buzzerLevel,right = stereo[1] + buzzerLevel;
        if (psgStereo) { left += a;right += b; } else { left += (a + b) / 2;right += (a + b) / 2; }
        if (!noOPL) _MakeOPL(&left,&right);
        stereo[0] = _Clamp(left);stereo[1] = _Clamp(right);
    }
    if (!hold) soundTime += cycles;
}

/**
 * @brief      Miss some out, but do what was written in it.
 */
static void _CatchUp(uint64_t until) { _DoUntil((uint32_t)until);soundTime = until; }

/**
 * @brief      The sound source : the sound task calls this for each block it plays.
 */
void KEEPINRAM(F256MakeSound)(int16_t *stereo,int frames) {
    static int32_t least = INT32_MAX,change = 0;
    static int blocks = 0;
    SIDFill(stereo,frames);
    _Lock();
    while (frames > 0) {
        const int n = (frames > BLOCK) ? BLOCK : frames;
        part += (uint64_t)n * F256_CLOCK;
        int32_t cycles = part / OUTPUT_RATE;
        part -= (uint64_t)cycles * OUTPUT_RATE;
        cycles += change * n / BLOCK;
        int32_t ahead = (int32_t)(machineTime - (uint32_t)soundTime) - cycles;      // How far the machine is
        if (ahead > FURTHEST) { _CatchUp(soundTime + ahead - NEAREST * 2);ahead = NEAREST * 2; }
        if (ahead < least) least = ahead;
        if (++blocks == WATCHED) {                                                  // Go a little faster or slower.
            change = (least - NEAREST) / WATCHED;
            if (change > MOST_CHANGE) change = MOST_CHANGE;
            if (change < -MOST_CHANGE) change = -MOST_CHANGE;
            blocks = 0;least = INT32_MAX;
        }
        _MakeBlock(stereo,n,cycles,ahead < 0);
        stereo += n * 2;frames -= n;
    }
    _Unlock();
}

// *******************************************************************************************
//
//                                  What the CPU does
//
// *******************************************************************************************

/**
 * @brief      Queue something for the sound to do.
 */
static void KEEPINRAM(_Queue)(int what,uint8_t reg,uint8_t data,uint64_t now) {
    const unsigned in = atomic_load_explicit(&eventIn,memory_order_relaxed);
    if (__builtin_expect(in - atomic_load_explicit(&eventOut,memory_order_acquire) == EVENTS,0)) {
        _Lock();_CatchUp(now);_Unlock();                                            // It is full, so nothing is being played.
    }
    events[in & (EVENTS - 1)] = (EVENT){ (uint32_t)now,what,reg,data };
    atomic_store_explicit(&eventIn,in + 1,memory_order_release);
}

/**
 * @brief      Write $D400 to $D61F.
 */
void KEEPINRAM(F256SoundWrite)(uint16_t a,uint8_t d,uint64_t now) {
    now >>= f256.fast;
    if (a < 0xD580) {
        if ((a & 0xFF) < 0x20) SIDWriteAt(a,d,_SIDTime(now));
    } else if (a < 0xD600) {
        if (f256.model == F256_JR) return;                                          // It hasn't one.
        if (a == 0xD580) { oplRegister = d;oplSecond = false; }
        if (a == 0xD582) { oplHigh = d;oplSecond = true; }
        if (a == 0xD581) _Queue(oplSecond ? WRITE_OPL_HIGH : WRITE_OPL,oplSecond ? oplHigh : oplRegister,d,now);
    } else {
        const int which = (a >> 3) & 3;                                             // Left, both, right
        if (which < 2) _Queue(WRITE_LEFT,0,d,now);
        if (which == 1 || which == 2) _Queue(WRITE_RIGHT,0,d,now);
    }
}

uint8_t F256SoundRead(uint16_t a,uint64_t now) {
    const int data = (a < 0xD580 && (a & 0xFF) < 0x20) ? SIDReadAt(a,_SIDTime(now >> f256.fast)) : 0;
    return (data < 0) ? 0 : data;
}

/**
 * @brief      $D6A0 has the buzzer (which only the F256Jr has), and $D6A1 which sounds are on both sides.
 */
void F256SoundSystem(uint8_t control,uint8_t mixing,uint64_t now) {
    static uint8_t was = 0;
    now >>= f256.fast;
    if (f256.model == F256_JR && ((control ^ was) & 0x10)) _Queue(WRITE_BUZZER,0,control & 0x10,now);
    was = control;
    if (((mixing ^ mixingNow) & 0x0C) == 0) return;
    if ((mixing ^ mixingNow) & 8) _SetSIDs((mixing & 8) != 0);
    mixingNow = mixing;
    _Queue(WRITE_MIXING,0,mixing,now);
}

void F256SoundReset(void) {
    oplRegister = oplHigh = 0;oplSecond = false;mixingNow = 0;
    _SetSIDs(false);
    SIDReset(_SIDTime(NOW));
    _Queue(RESET_ALL,0,0,NOW);
}

void KEEPINRAM(F256SoundLine)(void) { machineTime = (uint32_t)NOW; }

// *******************************************************************************************
//
//                                          Recording
//
// *******************************************************************************************

static void _Put(uint8_t *to,uint32_t value,int size) {
    while (size-- > 0) { *to++ = value;value >>= 8; }
}

/**
 * @brief      The .wav's header : 48kHz, stereo, 16 bits.
 */
static void _WriteHeader(uint32_t size) {
    uint8_t h[44];
    memcpy(h,"RIFF....WAVEfmt ",16);memcpy(h + 36,"data",4);
    _Put(h + 4,size + 36,4);_Put(h + 16,16,4);_Put(h + 20,1,2);_Put(h + 22,2,2);_Put(h + 24,OUTPUT_RATE,4);
    _Put(h + 28,OUTPUT_RATE * 4,4);_Put(h + 32,4,2);_Put(h + 34,16,2);_Put(h + 40,size,4);
    fwrite(h,1,sizeof(h),recording);
}

bool F256StartRecording(const char *name) {
    F256StopRecording();
    #ifdef RUNTIME
    recording = fopen(name,"wb");
    #endif
    if (recording == NULL) return false;
    recorded = 0;
    _WriteHeader(0);
    SNDSetSource(NULL);
    return true;
}

void F256StopRecording(void) {
    if (recording == NULL) return;
    rewind(recording);
    _WriteHeader(recorded);
    fclose(recording);
    recording = NULL;
    SNDSetSource(F256MakeSound);
}

/**
 * @brief      Each frame : if it is being recorded, make its sound now.
 */
void F256SoundFrame(void) {
    SIDAdvance(_SIDTime(NOW));
    if (recording == NULL) return;
    int16_t stereo[BLOCK * 2];
    _Lock();
    while (true) {
        const uint64_t all = part + (uint64_t)BLOCK * F256_CLOCK;
        const uint32_t cycles = all / OUTPUT_RATE;
        if (soundTime + cycles > NOW) break;
        part = all - (uint64_t)cycles * OUTPUT_RATE;
        SIDMake(_SIDTime(soundTime + cycles),stereo,BLOCK);
        _MakeBlock(stereo,BLOCK,cycles,false);
        recorded += fwrite(stereo,1,sizeof(stereo),recording);
    }
    _Unlock();
}
