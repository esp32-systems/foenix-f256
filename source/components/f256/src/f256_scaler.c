// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_scaler.c
//      Purpose :   Strips of 640 x 16 to 960 x 24, mixed : by the P4's scaler, or on the PC by software.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are two strips, so one can be drawn while the other is being scaled. Two pixels become three,
//      with half of each in the middle, and lines the same. So graphics, whose pixels are 2 x 2, come out as
//      3 x 3 exactly, with nothing mixed.
//

#include <stdlib.h>
#include "f256_local.h"
#include "f256_video.h"
#include "display_module.h"

#define WIDTH           (640)
#define BYTES           (3)                                                         // A pixel of the display. A strip's are $RRGGBB

static uint32_t *strips[2];
static int next = 0;
static bool whole = true;                                                           // Or as it is, in the middle

/**
 * @brief      Scale it, or not. Not while a frame is being drawn.
 */
void F256ScalerSet(bool scaled) { whole = scaled; }

/**
 * @brief      Where a line goes. 400 of them are in the middle.
 */
static int _Top(int y,int lines) {
    return whole ? (DSP_HEIGHT - lines * 3 / 2) / 2 + y * 3 / 2 : (DSP_HEIGHT - lines) / 2 + y;
}

#ifndef RUNTIME

#include "driver/ppa.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static ppa_client_handle_t client;
static uint8_t *frameBuffer;
static SemaphoreHandle_t freeStrips;                                                // How many are free

static bool IRAM_ATTR _Done(ppa_client_handle_t c,ppa_event_data_t *event,void *user) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(freeStrips,&woken);
    return woken == pdTRUE;
}

/**
 * @brief      Allocate the strips. Do this early, while there are large pieces of memory it can use.
 */
bool F256ScalerAllocate(void) {
    for (int i = 0;i < 2;i++) {
        strips[i] = heap_caps_aligned_calloc(64,WIDTH * F256_STRIP,4,MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    }
    return strips[0] != NULL && strips[1] != NULL;
}

/**
 * @brief      Start it (on core 1, so that its interrupts are there).
 */
bool F256ScalerInitialise(void) {
    ppa_client_config_t config = { .oper_type = PPA_OPERATION_SRM,.max_pending_trans_num = 2 };
    ppa_event_callbacks_t callbacks = { .on_trans_done = _Done };
    if (ppa_register_client(&config,&client) != ESP_OK ||
        ppa_client_register_event_callbacks(client,&callbacks) != ESP_OK) return false;
    freeStrips = xSemaphoreCreateCounting(2,2);
    return freeStrips != NULL;
}

/**
 * @return     A strip to draw in, when one is free.
 */
uint32_t *F256ScalerStrip(void) {
    xSemaphoreTake(freeStrips,portMAX_DELAY);
    return strips[next];
}

/**
 * @brief      Wait until everything sent has been done.
 */
void F256ScalerWait(void) {
    for (int i = 0;i < 2;i++) xSemaphoreTake(freeStrips,portMAX_DELAY);
    for (int i = 0;i < 2;i++) xSemaphoreGive(freeStrips);
}

/**
 * @brief      Scale the strip F256ScalerStrip() gave. This doesn't wait.
 *
 * @param[in]  y      Its first line
 * @param[in]  lines  How many the picture has, 480 or 400
 */
void F256ScalerSend(int y,int lines) {
    if (frameBuffer == NULL) frameBuffer = F256FrameBuffer();
    ppa_srm_oper_config_t op = {
        .in = { .buffer = strips[next],.pic_w = WIDTH,.pic_h = F256_STRIP,.block_w = WIDTH,.block_h = F256_STRIP,
                .srm_cm = PPA_SRM_COLOR_MODE_ARGB8888 },
        .out = { .buffer = frameBuffer,.buffer_size = DSP_STRIDE * DSP_HEIGHT,.pic_w = DSP_WIDTH,.pic_h = DSP_HEIGHT,
                 .block_offset_x = (DSP_WIDTH - (whole ? WIDTH * 3 / 2 : WIDTH)) / 2,.block_offset_y = _Top(y,lines),
                 .srm_cm = PPA_SRM_COLOR_MODE_RGB888 },
        .scale_x = whole ? 1.5 : 1.0,.scale_y = whole ? 1.5 : 1.0,.mode = PPA_TRANS_MODE_NON_BLOCKING,
    };
    if (ppa_do_scale_rotate_mirror(client,&op) != ESP_OK) xSemaphoreGive(freeStrips);
    next ^= 1;
}

#else

bool F256ScalerInitialise(void) { return true; }

bool F256ScalerAllocate(void) {
    for (int i = 0;i < 2;i++) strips[i] = calloc(WIDTH * F256_STRIP,4);
    return strips[0] != NULL && strips[1] != NULL;
}

uint32_t *F256ScalerStrip(void) { return strips[next]; }
void F256ScalerWait(void) { }

//
//      The display's bytes are blue, green and red. Two pixels to three have half of each in the middle.
//
static void _Put(uint8_t *to,uint32_t colour) { to[0] = colour;to[1] = colour >> 8;to[2] = colour >> 16; }

static void _Widen(uint8_t *to,const uint32_t *from) {
    for (int i = 0;i < WIDTH;i += 2,to += BYTES * 3,from += 2) {
        _Put(to,from[0]);_Put(to + BYTES * 2,from[1]);
        for (int j = 0;j < BYTES;j++) to[BYTES + j] = (to[j] + to[BYTES * 2 + j]) >> 1;
    }
}

void F256ScalerSend(int y,int lines) {
    static uint8_t rows[3][DSP_STRIDE];
    const int width = whole ? WIDTH * 3 / 2 : WIDTH,at = (DSP_WIDTH - width) / 2 * BYTES,size = width * BYTES;
    for (int i = 0;i < F256_STRIP;i += 2) {
        const uint32_t *first = strips[next] + i * WIDTH,*second = first + WIDTH;
        if (!whole) {
            for (int j = 0;j < WIDTH;j++) { _Put(rows[0] + at + j * BYTES,first[j]);_Put(rows[1] + at + j * BYTES,second[j]); }
            for (int j = 0;j < 2;j++) DSPRowOutput(rows[j],at,size,_Top(y + i,lines) + j,1);
            continue;
        }
        _Widen(rows[0] + at,first);_Widen(rows[2] + at,second);
        for (int j = at;j < at + size;j++) rows[1][j] = (rows[0][j] + rows[2][j]) >> 1;
        for (int j = 0;j < 3;j++) DSPRowOutput(rows[j],at,size,_Top(y + i,lines) + j,1);
    }
    next ^= 1;
}

#endif
