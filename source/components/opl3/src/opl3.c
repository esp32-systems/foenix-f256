// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      opl3.c
//      Purpose :   The YMF262 (OPL3) FM sound chip.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from Yamaha's data sheet, and from what has been published of the insides of the OPL family
//      by those who have photographed them : a quarter of a sine as logarithms (256 of them, 8 bits of
//      fraction), a table to change those back, and levels in steps of 3/16dB, so that nothing is multiplied.
//
//      There are 36 operators. An operator has a phase, an envelope, and one of 8 waves. Two of them are a
//      channel, the first changing the phase of the second, or both heard. Six pairs of channels can be
//      joined, for four operators in one of four ways. Three channels can be five drums instead.
//
//      The timers, which make no sound, aren't here.
//

#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "common_module.h"
#include "opl3_module.h"

#define OPERATORS       (36)
#define CHANNELS        (18)
#define SILENT          (511)                                                       // The envelope's quietest
#define TOO_QUIET       (0x1800)                                                    // A level whose sound is 0

enum { ATTACK,DECAY,SUSTAIN,RELEASE,OFF };

typedef struct {
    uint32_t phase,step;                                                            // 10 bits of it are after bit 9.
    uint16_t envelope;                                                              // 0 is loudest
    uint8_t state,wave;
    uint8_t attack,decay,release,sustain;                                           // As they are written
    uint8_t multiple,scaling,total;                                                 // scaling : of level, with frequency
    bool tremolo,vibrato,sustained,shortens;
    uint8_t rate;                                                                   // Added to the rates, for its frequency
    uint16_t level;                                                                 // The total and its scaling, in envelope steps
    uint8_t channel;
    uint8_t keys;                                                                   // Held by a note, or as a drum
} OPERATOR;

typedef struct {
    uint16_t frequency;                                                             // 10 bits
    uint8_t block,feedback;
    bool adds;                                                                      // Both operators are heard
    bool four;                                                                      // It is the first of a pair that is joined
    bool second;                                                                    // Or the second
    int32_t left,right;                                                             // All 1s, or 0
    int16_t before[2];                                                              // The first operator's last two
} CHANNEL;

static OPERATOR *operators = NULL;
static CHANNEL channels[CHANNELS];
static uint16_t logSine[256],power[256];
static uint8_t steps[16][8];                                                        // How much an envelope moves, by its rate
static bool isNew,drums,deepTremolo,deepVibrato,split;
static uint8_t drumKeys;
static uint32_t samples,noise;

//
//      The first operator of each channel, of 18. Its second is 3 later.
//
static const uint8_t firstOf[9] = { 0,1,2,6,7,8,12,13,14 };

/**
 * @brief      Work out the tables, and turn it on.
 */
bool OPL3Initialise(void) {
    if (operators == NULL) operators = calloc(OPERATORS,sizeof(OPERATOR));
    if (operators == NULL) return false;
    for (int i = 0;i < 256;i++) {
        logSine[i] = lround(-log2(sin((i + 0.5) * M_PI / 512)) * 256);
        power[i] = 1024 + lround((exp2((255 - i) / 256.0) - 1) * 1024);
    }
    //
    //      The first 4 are for the slow rates, that move on by 1 in 4, 5, 6 or 7 of 8 steps. The rest are the
    //      fast ones, that move each time by 1, 2 or 4, and twice that in 0, 2, 4 or 6 of 8.
    //
    static const uint8_t slow[4] = { 0xAA,0xBA,0xEE,0xFE },fast[4] = { 0x00,0x88,0xAA,0xEE };
    for (int i = 0;i < 16;i++) for (int j = 0;j < 8;j++) {
        if (i < 4) steps[i][j] = (slow[i] >> j) & 1;
        else steps[i][j] = (i >= 12) ? 4 : (1 << (i / 4 - 1)) << ((fast[i & 3] >> j) & 1);
    }
    OPL3Reset();
    return true;
}

/**
 * @brief      The first or second operator of a channel.
 */
static OPERATOR *_Operator(int channel,int which) {
    return &operators[(channel / 9) * 18 + firstOf[channel % 9] + which * 3];
}

/**
 * @brief      Something that an operator's frequency or level comes from has changed.
 */
static void _Refresh(OPERATOR *o) {
    static const uint8_t curve[16] = { 0,32,40,45,48,51,53,55,56,58,59,60,61,62,63,64 };
    static const uint8_t shifts[4] = { 8,1,2,0 };                                   // None, 3, 1.5 and 6dB an octave
    const CHANNEL *c = &channels[o->channel];
    const int key = (c->block << 1) | ((c->frequency >> (split ? 8 : 9)) & 1);
    o->rate = o->shortens ? key : key >> 2;
    int scale = curve[c->frequency >> 6] * 4 - (8 - c->block) * 32;
    if (scale < 0) scale = 0;
    o->level = o->total * 4 + (scale >> shifts[o->scaling]);
    const int m = (o->multiple == 0) ? 1 : (o->multiple == 11) ? 20 : (o->multiple == 13) ? 24 : (o->multiple == 14) ? 30 : o->multiple * 2;
    o->step = (((uint32_t)(c->frequency << c->block) >> 1) * m) >> 1;
}

static void _RefreshChannel(int n) { _Refresh(_Operator(n,0));_Refresh(_Operator(n,1)); }

/**
 * @brief      A key goes down or up : 1 is a note's, and 2 a drum's.
 */
static void _Key(OPERATOR *o,int which,bool on) {
    const uint8_t was = o->keys;
    if (on) o->keys |= which; else o->keys &= ~which;
    if (was == 0 && o->keys != 0) {
        o->state = ATTACK;o->phase = 0;
        if (o->attack * 4 + o->rate >= 60 && o->attack != 0) { o->envelope = 0;o->state = DECAY; }
    }
    if (was != 0 && o->keys == 0 && o->state != OFF) o->state = RELEASE;
}

/**
 * @brief      Which channels are joined.
 */
static void _Join(uint8_t data) {
    for (int i = 0;i < 6;i++) {
        const int n = (i / 3) * 9 + i % 3;
        channels[n].four = channels[n + 3].second = isNew && (data & (1 << i)) != 0;
    }
}

static uint8_t joined = 0;

void OPL3Reset(void) {
    memset(operators,0,OPERATORS * sizeof(OPERATOR));memset(channels,0,sizeof(channels));
    for (int i = 0;i < CHANNELS;i++) {
        channels[i].left = channels[i].right = -1;
        _Operator(i,0)->channel = _Operator(i,1)->channel = i;
    }
    for (int i = 0;i < OPERATORS;i++) { operators[i].envelope = SILENT;operators[i].state = OFF; }
    isNew = drums = deepTremolo = deepVibrato = split = false;
    drumKeys = joined = 0;samples = 0;noise = 1;
}

/**
 * @brief      The drums' keys : bass, snare, tom, cymbal and hi-hat, from bit 4 down.
 */
static void _Drums(uint8_t data) {
    drums = (data & 0x20) != 0;
    drumKeys = drums ? data & 31 : 0;
    _Key(_Operator(6,0),2,drumKeys & 16);_Key(_Operator(6,1),2,drumKeys & 16);
    _Key(_Operator(7,1),2,drumKeys & 8);_Key(_Operator(8,0),2,drumKeys & 4);
    _Key(_Operator(8,1),2,drumKeys & 2);_Key(_Operator(7,0),2,drumKeys & 1);
}

/**
 * @brief      A write to a channel's registers, $A0 to $C8.
 */
static void _WriteChannel(int n,int what,uint8_t data) {
    CHANNEL *c = &channels[n];
    if (what == 0xC0) {
        c->adds = data & 1;c->feedback = (data >> 1) & 7;
        c->left = (!isNew || (data & 0x10)) ? -1 : 0;c->right = (!isNew || (data & 0x20)) ? -1 : 0;
        return;
    }
    if (c->second) return;                                                          // The first has these for both.
    if (what == 0xA0) c->frequency = (c->frequency & 0x300) | data;
    else { c->frequency = (c->frequency & 0xFF) | ((data & 3) << 8);c->block = (data >> 2) & 7; }
    _RefreshChannel(n);
    if (c->four) { channels[n + 3].frequency = c->frequency;channels[n + 3].block = c->block;_RefreshChannel(n + 3); }
    if (what == 0xB0) for (int i = 0;i < (c->four ? 4 : 2);i++) _Key(_Operator(n + (i / 2) * 3,i & 1),1,data & 0x20);
}

/**
 * @brief      Write to a register.
 *
 * @param[in]  reg   The second half's are from $100.
 */
void OPL3Write(int reg,uint8_t data) {
    const int half = (reg >> 8) & 1,r = reg & 0xFF;
    if (r < 0x20) {
        if (reg == 0x105) { isNew = data & 1;_Join(joined); }
        if (reg == 0x104) { joined = data;_Join(data); }
        if (reg == 0x08) { split = (data & 0x40) != 0;for (int i = 0;i < CHANNELS;i++) _RefreshChannel(i); }
        return;
    }
    if (r == 0xBD) {
        if (half == 0) { deepTremolo = (data & 0x80) != 0;deepVibrato = (data & 0x40) != 0;_Drums(data); }
        return;
    }
    if (r >= 0xA0 && r < 0xD0) {
        if ((r & 15) < 9) _WriteChannel(half * 9 + (r & 15),r & 0xF0,data);
        return;
    }
    const int group = (r >> 3) & 3,place = r & 7;
    if (group == 3 || place > 5 || (r >= 0xD0 && r < 0xE0)) return;
    OPERATOR *o = &operators[half * 18 + group * 6 + place];
    switch (r & 0xE0) {
        case 0x20:
            o->tremolo = (data & 0x80) != 0;o->vibrato = (data & 0x40) != 0;o->sustained = (data & 0x20) != 0;
            o->shortens = (data & 0x10) != 0;o->multiple = data & 15;
            break;
        case 0x40:  o->scaling = data >> 6;o->total = data & 63;break;
        case 0x60:  o->attack = data >> 4;o->decay = data & 15;break;
        case 0x80:
            o->sustain = data >> 4;o->release = data & 15;
            if (o->sustain == 15) o->sustain = 31;                                  // (That is 93dB, not 45.)
            break;
        case 0xE0:  o->wave = data & (isNew ? 7 : 3);break;
    }
    _Refresh(o);
}

/**
 * @brief      Move an envelope on.
 */
static inline __attribute__((always_inline)) void _Envelope(OPERATOR *o) {
    if (o->state == OFF) return;
    if (o->state == DECAY && (o->envelope >> 4) >= o->sustain) o->state = SUSTAIN;
    int rate = o->release;
    if (o->state == ATTACK) rate = o->attack;
    else if (o->state == DECAY) rate = o->decay;
    else if (o->state == SUSTAIN && o->sustained) return;                           // It stays, as long as the key is down.
    if (rate == 0) return;
    rate = rate * 4 + o->rate;
    if (rate > 63) rate = 63;
    const int shift = (rate < 48) ? 12 - (rate >> 2) : 0;                           // Slow ones only move sometimes.
    if (samples & ((1u << shift) - 1)) return;
    const int by = steps[(rate < 48) ? rate & 3 : rate - 48][(samples >> shift) & 7];
    if (o->state == ATTACK) {
        o->envelope += (~(int)o->envelope * by) >> 3;                               // Quickly at first
        if (o->envelope == 0 || o->envelope > SILENT) { o->envelope = 0;o->state = DECAY; }
    } else {
        o->envelope += by;
        if (o->envelope >= SILENT) { o->envelope = SILENT;if (o->state != DECAY) o->state = OFF; }
    }
}

/**
 * @brief      A wave, at a phase and with a level.
 *
 * @param[in]  phase  10 bits are used.
 * @param[in]  level  In steps of 3/16dB
 *
 * @return     -4084 to 4084
 */
static inline __attribute__((always_inline)) int _Wave(int wave,uint32_t phase,uint32_t level) {
    uint32_t l = level << 3;
    bool negative = (phase & 0x200) != 0;
    if (wave >= 4 && wave < 6) {                                                    // Twice as fast, then nothing
        if (negative) return 0;
        phase <<= 1;
        negative = wave == 4 && (phase & 0x200) != 0;
    }
    switch (wave) {
        case 1:     if (negative) return 0;                                         // Half of it
                    break;
        case 2:     negative = false;break;                                         // Both halves up
        case 3:     if (phase & 0x100) return 0;                                    // Only the rising quarters
                    negative = false;break;
        case 6:     break;                                                          // Square
        case 7:     l += (negative ? (~phase & 0x1FF) : (phase & 0x1FF)) << 3;break; // Falling, by logarithm
    }
    if (wave < 6) l += logSine[(phase & 0x100) ? ~phase & 0xFF : phase & 0xFF];
    if (l >= TOO_QUIET) return 0;
    const int out = (power[l & 0xFF] << 1) >> (l >> 8);
    return negative ? -out : out;
}

static int tremoloNow,vibratoNow;                                                   // For this sample

/**
 * @brief      Move an operator's phase on.
 *
 * @return     It as it was, 10 bits
 */
static inline __attribute__((always_inline)) uint32_t _Phase(OPERATOR *o) {
    const uint32_t was = o->phase >> 9;
    uint32_t step = o->step;
    if (o->vibrato && (vibratoNow & 3) != 0) {
        const CHANNEL *c = &channels[o->channel];
        int range = c->frequency >> 7;                                              // Up to 7, in the 10 bits
        if (vibratoNow & 1) range >>= 1;
        if (!deepVibrato) range >>= 1;
        const int f = c->frequency + ((vibratoNow & 4) ? -range : range);
        const int m = (o->multiple == 0) ? 1 : (o->multiple == 11) ? 20 : (o->multiple == 13) ? 24 : (o->multiple == 14) ? 30 : o->multiple * 2;
        step = (((uint32_t)(f << c->block) >> 1) * m) >> 1;
    }
    o->phase = (o->phase + step) & 0x7FFFF;
    return was;
}

static inline __attribute__((always_inline)) uint32_t _Level(const OPERATOR *o) {
    return o->envelope + o->level + (o->tremolo ? tremoloNow : 0);
}

/**
 * @brief      An operator's next, its phase changed by another's.
 */
static inline __attribute__((always_inline)) int _Next(OPERATOR *o,int change) {
    const uint32_t phase = _Phase(o);
    _Envelope(o);
    return (o->state == OFF) ? 0 : _Wave(o->wave,phase + change,_Level(o));
}

/**
 * @brief      The first operator of a channel, which can change itself.
 */
static inline __attribute__((always_inline)) int _First(CHANNEL *c,OPERATOR *o) {
    const int change = c->feedback ? (c->before[0] + c->before[1]) >> (9 - c->feedback) : 0;
    const int out = _Next(o,change);
    c->before[1] = c->before[0];c->before[0] = out;
    return out;
}

/**
 * @brief      A channel of two operators, or the first of a pair with four.
 */
static int KEEPINRAM(_Channel)(int n) {
    CHANNEL *c = &channels[n];
    OPERATOR *a = _Operator(n,0),*b = _Operator(n,1);
    if (!c->four) {
        if (a->state == OFF && b->state == OFF) return 0;
        const int first = _First(c,a);
        return c->adds ? first + _Next(b,0) : _Next(b,first);
    }
    OPERATOR *d = _Operator(n + 3,0),*e = _Operator(n + 3,1);
    if (a->state == OFF && b->state == OFF && d->state == OFF && e->state == OFF) return 0;
    const int first = _First(c,a);
    if (!c->adds) {
        const int second = _Next(b,first);
        return channels[n + 3].adds ? second + _Next(e,_Next(d,0)) : _Next(e,_Next(d,second));
    }
    const int second = _Next(b,0);
    if (channels[n + 3].adds) { const int third = _Next(d,second);return first + third + _Next(e,0); }
    return first + _Next(e,_Next(d,second));
}

/**
 * @brief      Channels 7 and 8 as four drums. The hi-hat and cymbal are made from bits of both their phases, and
 *             noise. All the drums are twice as loud.
 */
static int KEEPINRAM(_MakeDrums)(void) {
    OPERATOR *hat = _Operator(7,0),*snare = _Operator(7,1),*tom = _Operator(8,0),*cymbal = _Operator(8,1);
    const uint32_t h = _Phase(hat),t = _Phase(cymbal),tomPhase = _Phase(tom);
    _Phase(snare);
    const int metal = (((h >> 2) ^ (h >> 7)) | ((h >> 3) ^ (t >> 5)) | ((t >> 3) ^ (t >> 5))) & 1,random = noise & 1;
    const int high = (h >> 8) & 1;
    _Envelope(hat);_Envelope(snare);_Envelope(tom);_Envelope(cymbal);
    int out = 0;
    if (hat->state != OFF) out += _Wave(hat->wave,(metal << 9) | ((metal ^ random) ? 0xD0 : 0x34),_Level(hat));
    if (snare->state != OFF) out += _Wave(snare->wave,(high << 9) | ((high ^ random) << 8),_Level(snare));
    if (tom->state != OFF) out += _Wave(tom->wave,tomPhase,_Level(tom));
    if (cymbal->state != OFF) out += _Wave(cymbal->wave,(metal << 9) | 0x80,_Level(cymbal));
    return out * 2;
}

/**
 * @brief      Is there nothing to hear ? Then its samples needn't be made.
 */
bool OPL3IsSilent(void) {
    for (int i = 0;i < OPERATORS;i++) if (operators[i].state != OFF) return false;
    return true;
}

/**
 * @brief      Make some samples.
 *
 * @param      stereo  Pairs of them, put here
 */
void KEEPINRAM(OPL3Make)(int16_t *stereo,int frames) {
    for (int i = 0;i < frames;i++) {
        const int t = (samples >> 6) % 210;                                         // 3.7 times a second : up, and down
        tremoloNow = ((t < 105) ? t : 210 - t) >> (deepTremolo ? 2 : 4);
        vibratoNow = (samples >> 10) & 7;                                           // 6.1 times a second
        int left = 0,right = 0;
        for (int n = 0;n < CHANNELS;n++) {
            if (channels[n].second) continue;
            if (drums && n == 7) { const int out = _MakeDrums();left += out;right += out;n = 8;continue; }
            int out = _Channel(n);
            if (drums && n == 6) out *= 2;
            left += out & channels[n].left;right += out & channels[n].right;
        }
        noise = (noise >> 1) | (((noise ^ (noise >> 14)) & 1) << 22);
        samples++;
        stereo[i * 2] = (left > 32767) ? 32767 : (left < -32768) ? -32768 : left;
        stereo[i * 2 + 1] = (right > 32767) ? 32767 : (right < -32768) ? -32768 : right;
    }
}
