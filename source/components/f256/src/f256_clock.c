// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_clock.c
//      Purpose :   The bq4802 clock chip, at $D690.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Its time is the real time, and a difference if a program has set it. It can interrupt from 32768 to
//      2 times a second, which the machine's own time is used for, and at a time of day.
//

#include <time.h>
#include <string.h>
#include "f256_local.h"
#ifdef _WIN32
#define localtime_r(from,to) localtime_s(to,from)                                   // (The other way round.)
#endif

#define EARLIEST        (1767225600)                                                // 1st January 2026, if nothing knows
#define PM              (0x80)

enum { SECONDS,SECONDS_ALARM,MINUTES,MINUTES_ALARM,HOURS,HOURS_ALARM,DAY,DAY_ALARM,WEEKDAY,MONTH,YEAR,RATES,ENABLES,FLAGS,CONTROL,CENTURY };

#define PERIODIC        (0x04)                                                      // In the enables, and flags
#define ALARM           (0x08)
#define BATTERY         (0x01)                                                      // In the flags : it is all right.
#define HOLD            (0x08)                                                      // In the control : don't change what is seen.
#define IS_24           (0x02)

static uint8_t registers[16];
static bool written = false;                                                        // The time has been, while it was held
static int64_t difference = 0;                                                      // Between it and the real time
static uint64_t nextTick = 0;                                                       // When it next interrupts
static time_t lastSecond = 0;

static uint8_t _BCD(int n) { return ((n / 10) << 4) | (n % 10); }
static int _Binary(int n) { return (n >> 4) * 10 + (n & 15); }

static time_t _RealTime(void) {
    const time_t now = time(NULL);
    return (now < EARLIEST) ? now + EARLIEST : now;
}

/**
 * @brief      Put the time in the registers.
 */
static void _ShowTime(void) {
    const time_t now = _RealTime() + difference;
    struct tm t;
    localtime_r(&now,&t);
    registers[SECONDS] = _BCD(t.tm_sec > 59 ? 59 : t.tm_sec);registers[MINUTES] = _BCD(t.tm_min);
    if (registers[CONTROL] & IS_24) registers[HOURS] = _BCD(t.tm_hour);
    else registers[HOURS] = _BCD((t.tm_hour + 11) % 12 + 1) | (t.tm_hour >= 12 ? PM : 0);
    registers[DAY] = _BCD(t.tm_mday);registers[WEEKDAY] = t.tm_wday + 1;registers[MONTH] = _BCD(t.tm_mon + 1);
    registers[YEAR] = _BCD(t.tm_year % 100);registers[CENTURY] = _BCD(19 + t.tm_year / 100);
}

/**
 * @brief      A program has changed the time : remember how different it is.
 */
static void _TakeTime(void) {
    struct tm t;
    memset(&t,0,sizeof(t));
    t.tm_sec = _Binary(registers[SECONDS] & 0x7F);t.tm_min = _Binary(registers[MINUTES] & 0x7F);
    t.tm_hour = _Binary(registers[HOURS] & 0x3F);
    if ((registers[CONTROL] & IS_24) == 0) t.tm_hour = t.tm_hour % 12 + ((registers[HOURS] & PM) ? 12 : 0);
    t.tm_mday = _Binary(registers[DAY] & 0x3F);t.tm_mon = _Binary(registers[MONTH] & 0x1F) - 1;
    t.tm_year = _Binary(registers[YEAR]) + (_Binary(registers[CENTURY]) - 19) * 100;t.tm_isdst = -1;
    const time_t wanted = mktime(&t);
    if (wanted != (time_t)-1) difference = (int64_t)wanted - _RealTime();
}

/**
 * @brief      How many cycles between interrupts : 30.5us, twice that and so on. 0 for none.
 */
static uint64_t _Period(void) {
    const int rate = registers[RATES] & 15;
    if (rate == 0 || (registers[ENABLES] & PERIODIC) == 0) return 0;
    return ((uint64_t)F256_CLOCK << (rate - 1 + f256.fast)) / 32768;
}

/**
 * @brief      A reset does nothing to the chip, but this may be the first.
 */
void F256ClockReset(uint64_t now) {
    registers[RATES] = 0;registers[ENABLES] = 0;registers[FLAGS] = BATTERY;registers[CONTROL] = 0x04 | IS_24;
    written = false;nextTick = now;lastSecond = _RealTime();
}

static void _UpdateLine(void) { F256InterruptLevel(F256_INT_CLOCK,(registers[FLAGS] & registers[ENABLES] & (PERIODIC | ALARM)) != 0); }

void KEEPINRAM(F256ClockUpdate)(uint64_t now) {
    if (now < nextTick || (registers[RATES] & 15) == 0) return;
    const uint64_t period = _Period();
    if (period == 0) return;
    nextTick += ((now - nextTick) / period + 1) * period;
    registers[FLAGS] |= PERIODIC;
    _UpdateLine();
}

uint32_t KEEPINRAM(F256ClockNext)(uint64_t now) {
    if ((registers[ENABLES] & PERIODIC) == 0 || (registers[RATES] & 15) == 0) return 0xFFFFFFFF;
    return (nextTick > now) ? nextTick - now : 1;
}

/**
 * @brief      Is an alarm's field the same, or not looked at ? Its top two bits are on for that.
 */
static bool _Matches(int at,int alarm) { return (registers[alarm] & 0xC0) == 0xC0 || registers[alarm] == registers[at]; }

/**
 * @brief      Each frame : has it got to the next second, and is that the alarm ?
 */
void F256ClockFrame(void) {
    const time_t now = _RealTime() + difference;
    if (now == lastSecond) return;
    lastSecond = now;
    if (registers[CONTROL] & HOLD) return;
    _ShowTime();
    if (_Matches(SECONDS,SECONDS_ALARM) && _Matches(MINUTES,MINUTES_ALARM) && _Matches(HOURS,HOURS_ALARM) &&
        _Matches(DAY,DAY_ALARM)) { registers[FLAGS] |= ALARM;_UpdateLine(); }
}

/**
 * @brief      Read a register. Reading the flags clears them.
 */
uint8_t F256ClockRead(int reg) {
    if (reg < RATES || reg == CENTURY) { if ((registers[CONTROL] & HOLD) == 0) _ShowTime(); }
    const uint8_t data = registers[reg];
    if (reg == FLAGS) { registers[FLAGS] = BATTERY;_UpdateLine(); }
    return data;
}

void F256ClockWrite(int reg,uint8_t data,uint64_t now) {
    if (reg == FLAGS) return;
    const uint8_t was = registers[reg];
    registers[reg] = data;
    if (reg == CONTROL) {
        if ((was & HOLD) != 0 && (data & HOLD) == 0 && written) { _TakeTime();written = false; }
        if ((was & HOLD) == 0 && (data & HOLD) != 0) _ShowTime();
    } else if (reg == RATES || reg == ENABLES) {
        nextTick = now + _Period();
        _UpdateLine();
        F256StopCPU();
    } else if (reg == CENTURY || reg >= WEEKDAY || (reg & 1) == 0) {
        written = true;
        if ((registers[CONTROL] & HOLD) == 0) { _TakeTime();written = false; }
    }
}
