// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_video.c
//      Purpose :   The picture : queueing it as the machine runs, and putting it on the display.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      At the end of each line that is shown, it is queued with a copy of TinyVicky's registers. On the
//      board core 1 draws it, while the CPU carries on. The PC draws it at once. Writes to colours and
//      sprites are queued too, to be done between the same two lines. The machine's memory is shared, with the
//      characters and fonts : a change to those while the drawing is behind may be seen a little early.
//
//      The display is 1280 x 720, and the picture is 960 x 720 in the middle, or 960 x 600 at 70Hz.
//      f256_scaler.c makes that from strips of eight lines.
//

#include <string.h>
#include <stdlib.h>
#include "f256_local.h"
#include "f256_video.h"
#include "tinyvicky_draw.h"
#include "display_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define BYTES           (3)                                                         // A pixel

typedef struct {
    uint32_t writesTo;                                                              // Do these before it
    int16_t line;                                                                   // -1 for none, only the writes
    int16_t lines;                                                                  // How many the picture has
    TVDISPLAY d;
} VIDEOJOB;

static bool drawing = false,redraw = true;                                          // This frame is being drawn

void F256RedrawAll(void) { redraw = true; }

static bool scaled = true;                                                          // Or as it is, in the middle

// *******************************************************************************************
//
//                                  Drawing (on core 1)
//
// *******************************************************************************************

static uint8_t *strip = NULL;
static int linesWere = TV_SHOWN;

/**
 * @brief      Put a line in the strip : four pixels are three words.
 */
static void KEEPINRAM(_ToStrip)(uint32_t *to,const uint32_t *from) {
    for (const uint32_t *end = from + TV_WIDTH;from != end;from += 4,to += 3) {
        const uint32_t a = from[0],b = from[1],c = from[2],d = from[3];
        to[0] = a | (b << 24);to[1] = (b >> 8) | (c << 16);to[2] = (c >> 16) | (d << 8);
    }
}

/**
 * @brief      Draw a line.
 */
static void KEEPINRAM(_Do)(const VIDEOJOB *j) {
    const int y = j->line;
    if (y < 0) return;
    if (y == 0 && j->lines != linesWere) {                                          // The picture is another size : clear what is
        linesWere = j->lines;                                                       // round it.
        F256ScalerWait();
        uint8_t *all = F256FrameBuffer();
        if (all != NULL) { memset(all,0,DSP_STRIDE * DSP_HEIGHT);DSPFlush(0,DSP_HEIGHT); }
    }
    const int inStrip = y & (F256_STRIP - 1);
    if (inStrip == 0 || strip == NULL) strip = F256ScalerStrip();
    _ToStrip((uint32_t *)(strip + inStrip * TV_WIDTH * BYTES),TVDrawLine(&j->d,y));
    if (inStrip == F256_STRIP - 1) { F256ScalerSend(y - inStrip,j->lines);strip = NULL; }
}

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    void *p = heap_caps_calloc(1,size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (p == NULL) LOG("Video : no room for %d",size);
    return p;
    #endif
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static VIDEOJOB only;

static bool _QueueInitialise(void) { return F256ScalerInitialise(); }
static VIDEOJOB *_NextJob(void) { return &only; }
static void _Queue(void) { _Do(&only); }
bool F256VideoReady(void) { return true; }
uint8_t *F256FrameBuffer(void) { return DSPGetFrameBuffer(); }

void F256VideoFlush(void) { }

void TVVideoWrite(uint32_t address,uint8_t data) { TVDrawWrite(address,data); }

#else

#define JOBS            (512)                                                       // More than a frame's (a power of 2)
#define WRITES          (4096)
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

static VIDEOJOB *jobs;
static uint32_t *writes;                                                            // Address and data
static uint32_t written = 0,applied = 0,added = 0,taken = 0;                        // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;
static volatile int started = 0;                                                    // 1 if it did, -1 if not
static uint8_t *frameBuffer = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    started = F256ScalerInitialise() ? 1 : -1;
    if (started < 0) LOG("Video : no scaler");
    while (true) {
        while (taken != GET(added)) {
            const VIDEOJOB *j = &jobs[taken % JOBS];
            while (applied != j->writesTo) { TVDrawWrite(writes[applied % WRITES] >> 8,writes[applied % WRITES]);SET(applied,applied + 1); }
            _Do(j);
            SET(taken,taken + 1);
        }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static VIDEOJOB *KEEPINRAM(_NextJob)(void) {
    while (added - GET(taken) >= JOBS) { }
    return &jobs[added % JOBS];
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

static void KEEPINRAM(_Queue)(void) {
    VIDEOJOB *j = &jobs[added % JOBS];
    const bool now = j->line < 0 || j->line == j->lines - 1;
    j->writesTo = written;
    SET(added,added + 1);
    if (now || added - GET(taken) >= WAKE_AT) _Wake();
}

/**
 * @brief      Queue a write to a colour, or sprite memory.
 */
void KEEPINRAM(TVVideoWrite)(uint32_t address,uint8_t data) {
    const uint32_t waiting = written - GET(applied);
    if (waiting >= WRITES / 2 && (waiting >= WRITES || (written & 255) == 0)) {     // Have some done before it is full.
        _NextJob()->line = -1;_Queue();
        while (written - GET(applied) >= WRITES) { }
    }
    writes[written % WRITES] = address << 8 | data;
    written++;
}

bool KEEPINRAM(F256VideoReady)(void) { return GET(taken) == GET(added); }

/**
 * @brief      Wait until everything queued is drawn : the frame buffer is wanted.
 */
static void _WaitForAll(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    _Wake();
    while (GET(taken) != GET(added)) vTaskDelay(1);
}

void F256VideoFlush(void) {
    _NextJob()->line = -1;_Queue();
    _WaitForAll();
}

uint8_t *F256FrameBuffer(void) { return frameBuffer; }

static bool _QueueInitialise(void) {
    frameBuffer = DSPGetFrameBuffer();
    jobs = _Allocate(JOBS * sizeof(VIDEOJOB));writes = _Allocate(WRITES * sizeof(uint32_t));
    if (!jobs || !writes) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    while (started == 0) vTaskDelay(1);
    DSPSetWait(_WaitForAll);
    return started > 0;
}

#endif

/**
 * @brief      The picture : 1.5 times its size, or as it is, in the middle.
 */
void F256SetScaled(bool on) {
    if (on == scaled) return;
    F256VideoFlush();
    scaled = on;F256ScalerSet(on);
    if (DSPGetFrameBuffer() != NULL) { DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0);DSPFlush(0,DSP_HEIGHT); }
    redraw = true;
}

bool F256IsScaled(void) { return scaled; }

/**
 * @brief      Start the video. Before anything is written to TinyVicky.
 *
 * @return     false if there is no memory.
 */
bool F256VideoInitialise(void) { return F256ScalerAllocate() && TVDrawInitialise() && _QueueInitialise(); }

/**
 * @brief      A frame is starting. One the same as the last isn't drawn. Graphics are in the machine's memory, and
 *             nothing says when that has changed, so they always are.
 */
void F256VideoStartFrame(bool draw) {
    drawing = draw && (redraw || tinyVicky.changed || (tinyVicky.display.control[0] & TV_GRAPHICS));
    if (!drawing) return;
    redraw = false;
    tinyVicky.changed = false;
}

void KEEPINRAM(F256VideoEndLine)(int line) {
    if (!drawing) return;
    VIDEOJOB *j = _NextJob();
    j->line = line;j->lines = TVShownLines();j->d = tinyVicky.display;
    _Queue();
}

void F256VideoEndFrame(void) { drawing = false; }
