// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tinyvicky_draw.c
//      Purpose :   TinyVicky's picture, a line at a time.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      On the board another core does this, so everything but the characters, fonts and the machine's
//      memory is given to it : TVDISPLAY for each line, and TVDrawWrite() for the rest.
//
//      Graphics are 320 across, and each line of them is two of the display's. The second is only made
//      again if something has changed. From the back they are the background, sprites of layer 3, layer 2,
//      sprites of layer 2, layer 1, sprites of layer 1, layer 0, and sprites of layer 0.
//

#include <string.h>
#include <stdlib.h>
#include "common_module.h"
#include "tinyvicky_draw.h"

#define GRAPHICS_WIDTH  (320)
#define NO_SPRITE       (0xFF)

static const uint8_t *ram = NULL;                                                   // The machine's
static uint32_t ramMask = 0;

//
//      The drawing's own copies.
//
static uint32_t (*colours)[256];                                                    // Four sets, $RRGGBB
static uint32_t textColours[2][16];                                                 // Foreground, background
static uint8_t (*gammaTable)[256];                                                  // Blue, green, red
static uint8_t *sprites;                                                            // Their registers
static uint8_t *pointer;                                                            // The mouse's, 16 x 16

static uint32_t *line;                                                              // What is being made
static uint32_t *graphics;                                                          // 320, kept for the second line of two
static uint8_t *spriteLayer;                                                        // At each of them, the front sprite's
static uint32_t *spriteColour;
static TVDISPLAY graphicsFor;                                                       // What 'graphics' was made with,
static int graphicsLine = -1;                                                       // and for which line, of 240
static int onlyGraphics = -1;                                                       // The last line made of nothing else

static void *_Allocate(int size) {
    void *p = calloc(1,size);
    if (p == NULL) LOG("TinyVicky : no room for %d",size);
    return p;
}

bool TVDrawInitialise(void) {
    colours = _Allocate(4 * 256 * 4);gammaTable = _Allocate(3 * 256);
    sprites = _Allocate(TV_SPRITES * 8);pointer = _Allocate(256);
    graphics = _Allocate(GRAPHICS_WIDTH * 4);
    spriteLayer = _Allocate(GRAPHICS_WIDTH);spriteColour = _Allocate(GRAPHICS_WIDTH * 4);
    return colours && gammaTable && sprites && pointer && graphics && spriteLayer && spriteColour;
}

/**
 * @brief      Where bitmaps, tiles and sprites are.
 *
 * @param      memory  The machine's RAM
 * @param[in]  size    A power of 2
 */
void TVDrawSetMemory(const uint8_t *memory,uint32_t size) { ram = memory;ramMask = size - 1; }

/**
 * @brief      Change one byte of a colour : they are blue, green, red and one that isn't used.
 */
static void _SetColour(uint32_t *colour,int byte,uint8_t data) {
    if (byte < 3) *colour = (*colour & ~(0xFFu << (byte * 8))) | ((uint32_t)data << (byte * 8));
}

/**
 * @brief      A write to a colour, sprite, gamma or the pointer.
 *
 * @param[in]  address  The page in bits 16 and 17
 */
void KEEPINRAM(TVDrawWrite)(uint32_t address,uint8_t data) {
    const uint32_t a = address & 0xFFFF;
    graphicsLine = -1;
    if (address >= 0x10000) {
        const uint32_t n = a - 0xD000;
        if (n < 0x1000) _SetColour(&colours[n >> 10][(n >> 2) & 255],n & 3,data);
    } else if (a >= 0xD900) {
        if (a < 0xDB00) sprites[a - 0xD900] = data;
    } else if (a >= 0xD800) {
        if (a < 0xD880) _SetColour(&textColours[(a >> 6) & 1][(a >> 2) & 15],a & 3,data);
    } else if (a >= 0xCC00) {
        if (a < 0xCD00) pointer[a - 0xCC00] = data;
    } else if ((a & 0x3FF) < 256 && a >= 0xC000) gammaTable[(a >> 10) & 3][a & 255] = data;
}

static uint32_t _Get24(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16); }
static int _Get16(const uint8_t *p) { return p[0] | (p[1] << 8); }

// *******************************************************************************************
//
//                                          Layers
//
// *******************************************************************************************

/**
 * @brief      Put some pixels in 'graphics', four at a time : colour 0 is clear.
 *
 * @param      to     Where they go
 * @param[in]  from   Where they are in the memory
 * @param[in]  count  How many, a multiple of 4
 */
static inline __attribute__((always_inline)) void _PutPixels(uint32_t *to,uint32_t from,int count,const uint32_t *lut) {
    from &= ramMask;
    if ((from & 3) != 0 || from + count > ramMask) {                                // Not at a word, or round the end
        for (int i = 0;i < count;i++) { const int c = ram[(from + i) & ramMask];if (c != 0) to[i] = lut[c]; }
        return;
    }
    const uint32_t *p = (const uint32_t *)(const void *)(ram + from);
    for (const uint32_t *end = to + count;to != end;to += 4) {
        const uint32_t four = *p++;
        if (four == 0) continue;
        if ((four & 0xFF) != 0) to[0] = lut[four & 0xFF];
        if ((four & 0xFF00) != 0) to[1] = lut[(four >> 8) & 0xFF];
        if ((four & 0xFF0000) != 0) to[2] = lut[(four >> 16) & 0xFF];
        if ((four >> 24) != 0) to[3] = lut[four >> 24];
    }
}

/**
 * @brief      One of the three bitmaps : 320 across, with nothing between its lines.
 */
static void KEEPINRAM(_DrawBitmap)(const uint8_t *r,int y) {
    _PutPixels(graphics,_Get24(r + 1) + y * GRAPHICS_WIDTH,GRAPHICS_WIDTH,colours[(r[0] >> 1) & 3]);
}

/**
 * @brief      One of the three maps of tiles. The chip starts a tile further on than its registers say, and doesn't
 *             go back to the start of a row, or the map, at its end : what is next in memory is shown. Programs are made
 *             for that (see hardware.md).
 *
 * @param[in]  sets  The eight sets' registers
 */
static void KEEPINRAM(_DrawMap)(const uint8_t *r,const uint8_t (*sets)[4],int y) {
    const int size = (r[0] & 0x10) ? 8 : 16,shift = (size == 8) ? 3 : 4;
    const int across = _Get16(r + 4) & 0x3FF;
    int sx = _Get16(r + 8) & 0x3FFF,sy = _Get16(r + 10) & 0x3FFF;                   // Tiles from bit 4, and pixels below it,
    if (size == 8) { sx >>= 1;sy >>= 1; }                                           // which for the small ones are bits 1 to 3.
    const int py = y + sy,inTile = py & (size - 1);
    uint32_t at = _Get24(r + 1) + ((py >> shift) * across + (sx >> shift) + 1) * 2;
    int px = sx & (size - 1);
    for (int x = 0;x < GRAPHICS_WIDTH;at += 2) {
        const int entry = ram[at & ramMask] | (ram[(at + 1) & ramMask] << 8);
        const uint8_t *set = sets[(entry >> 8) & 7];
        const uint32_t *lut = colours[(entry >> 11) & 3];
        const int tile = entry & 255;
        uint32_t from = _Get24(set);
        if (set[3] & 8) from += ((((tile >> 4) << shift) + inTile) << (shift + 4)) + ((tile & 15) << shift);
        else from += ((tile << shift) + inTile) << shift;                           // A picture 16 tiles across, or 1
        if (px == 0 && x + size <= GRAPHICS_WIDTH) { _PutPixels(graphics + x,from,size,lut);x += size;continue; }
        for (;px < size && x < GRAPHICS_WIDTH;px++,x++) {
            const int c = ram[(from + px) & ramMask];
            if (c != 0) graphics[x] = lut[c];
        }
        px = 0;
    }
}

/**
 * @brief      Find the sprite in front at each pixel : the lowest number, whatever its layer.
 *
 * @return     Which layers have any, a bit each
 */
static int KEEPINRAM(_FindSprites)(int y) {
    int layers = 0;
    for (int i = TV_SPRITES - 1;i >= 0;i--) {
        const uint8_t *s = sprites + i * 8;
        if ((s[0] & 1) == 0) continue;
        const int size = 32 - ((s[0] >> 5) & 3) * 8,row = y - (_Get16(s + 6) - 32);
        if (row < 0 || row >= size) continue;
        if (layers == 0) memset(spriteLayer,NO_SPRITE,GRAPHICS_WIDTH);
        const int layer = (s[0] >> 3) & 3,left = _Get16(s + 4) - 32;
        const uint32_t *lut = colours[(s[0] >> 1) & 3];
        const uint32_t from = _Get24(s + 1) + row * size;
        layers |= 1 << layer;
        for (int x = (left < 0) ? -left : 0;x < size && left + x < GRAPHICS_WIDTH;x++) {
            const int c = ram[(from + x) & ramMask];
            if (c != 0) { spriteLayer[left + x] = layer;spriteColour[left + x] = lut[c]; }
        }
    }
    return layers;
}

/**
 * @brief      Make a line of graphics.
 *
 * @param[in]  y     0 to 239
 */
static void KEEPINRAM(_DrawGraphics)(const TVDISPLAY *d,int y) {
    const int on = d->control[0];
    const uint32_t background = _Get24(d->control + 13);
    for (int x = 0;x < GRAPHICS_WIDTH;x++) graphics[x] = background;
    const int withSprites = (on & TV_SPRITES_ON) ? _FindSprites(y) : 0;
    for (int layer = 3;layer >= 0;layer--) {
        if (layer < 3) {                                                            // There is no layer 3, only its sprites.
            const int which = (layer == 2) ? d->control[3] & 7 : (d->control[2] >> (layer * 4)) & 7;
            if (which < 3) {
                if ((on & TV_BITMAPS) && (d->bitmap[which][0] & 1)) _DrawBitmap(d->bitmap[which],y);
            } else if (which >= 4 && which < 7) {
                if ((on & TV_TILES) && (d->map[which - 4][0] & 1)) _DrawMap(d->map[which - 4],d->set,y);
            }
        }
        if (withSprites & (1 << layer)) {
            for (int x = 0;x < GRAPHICS_WIDTH;x++) if (spriteLayer[x] == layer) graphics[x] = spriteColour[x];
        }
    }
}

// *******************************************************************************************
//
//                                          Text
//
// *******************************************************************************************

/**
 * @brief      Put the text on the line.
 *
 * @param[in]  over  0 on its own, or 1 with a clear background, or 2 with only its colour 0 clear
 * @param[in]  left  Where it starts, after the border
 *
 * @return     true if there was any
 */
static bool KEEPINRAM(_DrawText)(const TVDISPLAY *d,int y,int left,int over) {
    const int sx = (d->control[1] & TV_DOUBLE_X) ? 1 : 0,sy = (d->control[1] & TV_DOUBLE_Y) ? 1 : 0;
    const int across = 80 >> sx,row = (y >> sy) >> 3,inCell = (y >> sy) & 7;
    const uint8_t *text = tinyVicky.page[2] + row * across,*colour = tinyVicky.page[3] + row * across;
    const uint8_t *font = tinyVicky.page[1] + ((d->control[1] & TV_FONT_SET) ? 0x800 : 0) + inCell;
    const int cursor = (d->cursor && _Get16(d->control + 0x16) == row) ? _Get16(d->control + 0x14) : -1;
    const int width = 8 << sx;
    bool any = false;
    for (int column = 0,x = left;column < across && x < TV_WIDTH;column++,x += width) {
        const int c = (column == cursor) ? d->control[0x12] : text[column];
        const int bits = font[c * 8],fore = colour[column] >> 4,back = colour[column] & 15;
        const uint32_t f = textColours[0][fore],b = textColours[1][back];
        const bool clear = over == 1 || (over == 2 && back == 0);
        if (clear && bits == 0) continue;
        any = true;
        const int most = (TV_WIDTH - x < width) ? TV_WIDTH - x : width;
        for (int i = 0;i < most;i++) {
            if (bits & (0x80 >> (i >> sx))) line[x + i] = f; else if (!clear) line[x + i] = b;
        }
    }
    return any;
}

/**
 * @brief      The mouse's pointer : greys, of which 0 is clear.
 */
static void _DrawPointer(const uint8_t *r,int y) {
    const int x = _Get16(r + 2),row = y - _Get16(r + 4);
    if (row < 0 || row > 15) return;
    for (int i = 0;i < 16 && x + i < TV_WIDTH;i++) {
        const uint32_t grey = pointer[row * 16 + i];
        if (grey != 0) line[x + i] = grey * 0x010101;
    }
}

/**
 * @brief      Draw a line.
 *
 * @param      d     The registers
 * @param[in]  y     0 to 479, or 399
 * @param      to    Where to put its 640 pixels, $RRGGBB. If y is odd, the line above it has to be just before that.
 */
void KEEPINRAM(TVDrawLine)(const TVDISPLAY *d,int y,uint32_t *to) {
    const int on = d->control[0],shown = (d->control[1] & TV_70HZ) ? TV_SHOWN_70 : TV_SHOWN;
    const bool border = (d->control[4] & 1) != 0;
    const int width = border ? d->control[8] & 31 : 0,height = border ? d->control[9] & 31 : 0;
    const int last = onlyGraphics;
    line = to;onlyGraphics = -1;
    if ((on & TV_BLANK) || y >= shown) { memset(line,0,TV_WIDTH * 4);return; }
    const uint32_t borderColour = _Get24(d->control + 5);
    if (border && (y < height || y >= shown - height)) {
        for (int x = 0;x < TV_WIDTH;x++) line[x] = borderColour;
    } else {
        const bool text = (on & TV_TEXT) != 0,under = (on & TV_GRAPHICS) && (!text || (on & TV_OVERLAY));
        bool again = false;                                                         // The line before has these graphics
        if (under) {
            const int half = y >> 1;
            again = last == y - 1;
            if (half != graphicsLine || memcmp(d,&graphicsFor,sizeof(TVDISPLAY)) != 0 || (y & 1) == 0) {
                _DrawGraphics(d,half);
                graphicsLine = half;graphicsFor = *d;again = false;
            }
            if (again) memcpy(line,line - TV_WIDTH,TV_WIDTH * 4);
            else for (int x = 0;x < GRAPHICS_WIDTH;x++) line[x * 2] = line[x * 2 + 1] = graphics[x];
        } else memset(line,0,TV_WIDTH * 4);
        const bool any = text && _DrawText(d,y - height,width,!under ? 0 : (d->control[1] & TV_FONT_OVERLAY) ? 2 : 1);
        if (under && !any && !border && !(d->mouse[0] & 1) && !(on & TV_GAMMA)) onlyGraphics = y;
        if (border) for (int x = 0;x < width;x++) line[x] = line[TV_WIDTH - 1 - x] = borderColour;
    }
    if (d->mouse[0] & 1) _DrawPointer(d->mouse,y);
    if (on & TV_GAMMA) {
        for (int x = 0;x < TV_WIDTH;x++) {
            const uint32_t c = line[x];
            line[x] = (gammaTable[2][c >> 16] << 16) | (gammaTable[1][(c >> 8) & 255] << 8) | gammaTable[0][c & 255];
        }
    }
}
