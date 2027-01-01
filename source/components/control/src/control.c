// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the F256 from the PC, over the serial link.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial
//      link : on the board the USB-C port the log uses, in the runtime a TCP port (-control).
//      They are done by CTLUpdate(), between the F256's frames.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK F256CONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <frames left to run> <frame count>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      ZERO <file> <offset> <n>    Write zeros, as WRITE
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      REGS                        OK then A X Y S P PC, and $00 and $01 (the MMU's and I/O's control)
//      SETREG <reg> <value>        One of those
//      PEEK <address> <n>          OK <data> : up to 4096 bytes, as the CPU sees them now, with no side effects
//      POKE <address> <data>
//      MEM <address> <n>           OK <data> : the machine's memory, 0 to 13FFFF
//      SETMEM <address> <data>
//      IO <page> <address> <n>     OK <data> : an I/O page's memory (C000 to DFFF), whatever the CPU sees
//      MMU                         OK <lut> <32 slots> : the LUT in use, and all four
//      RESET <hard>                1 as if turned off and on, 0 as the reset button
//      MODEL [K|J|K2|J2]           OK <the same> : an F256K, F256Jr, F256K2 or F256Jr2, once it is reset
//      CARD [C|D|N|- <name> [MB]]  OK <C|D|-> <name> : the SD card. C an image on the storage, D a directory of
//                                  it, N a new image, - none
//      CART [name]                 OK <name> : the cartridge, - to take it out. Reset after changing it
//      LOAD <name>                 Start a program on the storage, once BASIC is ready
//      TYPE [text]                 OK <0|1> : type this, once BASIC is ready. 1 if it still is
//      JOY <n> <buttons>           Hold a joystick's buttons, until the next JOY
//      PAD <n> <buttons>           The same, of a SNES pad
//      MOUSE <x> <y> [buttons]     Move the mouse, right and down, 16 bits each
//      PAUSE, RESUME               Stop and start the F256
//      RUN <frames>                Run that many frames, then pause
//      C816 [0|1]                  OK <n> : a 65C816, once it is reset, or not
//      SPEED [n]                   OK <n> : times real speed, 0 flat out
//      KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
//      NETWORK [<in>]              OK <state> <address> : 0 off, 1 broken, 2 no cable, 3 no address,
//                                  4 ready. <in> 0 pretends that the cable is out, 1 in
//      REPORT <type> <id> <data>   Pretend that a USB device sent this : D (its descriptor), G
//                                  (a pad), U (unplugged) or M (mouse). id is its VID and PID
//      STATS                       OK <us> <cycles> <us busy> <frames> <drawn> <free memory>
//      SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
//      TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
//      LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
//                                  digits, colour 6 (red, green, blue) ; or = as the one above
//

#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "control_module.h"
#include "f256_module.h"
#include "tinyvicky_module.h"
#include "network_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "cpu65c02.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_REPORT      (512)                                                       // and a USB report
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (DSP_WIDTH * 9 + 64)                                        // (A LINE, with every pixel different)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char *command = NULL;                                                        // The line coming in
static int commandLength = 0;
static char *reply;                                                                  // The line going out
static uint8_t *data;                                                               // (These are malloced : in PSRAM on the board.)
static bool connected = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

static int _Digit(char c) {
    c = toupper(c);
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

//
//      An argument as a number.
//
static bool _Number(int n,uint32_t *value) {
    if (n >= argumentCount || *arguments[n] == '\0') return false;
    *value = 0;
    for (char *p = arguments[n];*p != '\0';p++) {
        int d = _Digit(*p);
        if (d < 0) return false;
        *value = (*value << 4) | d;
    }
    return true;
}

//
//      An argument as bytes (two digits each), into a buffer : returns the count, -1 if bad.
//
static int _Bytes(int n,uint8_t *buffer,int size) {
    if (n >= argumentCount) return -1;
    char *p = arguments[n];
    int count = 0;
    while (p[0] != '\0') {
        int h = _Digit(p[0]),l = (p[1] != '\0') ? _Digit(p[1]) : -1;
        if (h < 0 || l < 0 || count >= size) return -1;
        buffer[count++] = (h << 4) | l;
        p += 2;
    }
    return count;
}

//
//      An argument as a name (bytes, ended with a zero).
//
static bool _Name(int n,char *name) {
    int count = _Bytes(n,(uint8_t *)name,FS_MAXFILENAMESIZE);
    if (count < 0) return false;
    name[count] = '\0';
    return true;
}

// *******************************************************************************************
//
//                                      Replies
//
// *******************************************************************************************

static void _Reply(const char *text) {
    strcpy(reply,text);
}

static void _AddHex(const uint8_t *bytes,int count) {
    static const char hex[] = "0123456789ABCDEF";
    char *p = reply + strlen(reply);
    for (int i = 0;i < count && p - reply < LINE_SIZE - 4;i++) {
        *p++ = hex[bytes[i] >> 4];*p++ = hex[bytes[i] & 15];
    }
    *p = '\0';
}

static void _AddText(const char *format,uint32_t value) {
    int n = strlen(reply);
    snprintf(reply + n,LINE_SIZE - n,format,(unsigned)value);
}

static void _Error(const char *message,int32_t code) {
    snprintf(reply,LINE_SIZE,"ERR %s (%d)",message,(int)code);
}

// *******************************************************************************************
//
//                                      File commands
//
// *******************************************************************************************

static void _Dir(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t h = FSOpenDirectory(name[0] == '\0' ? "/" : name);
    if (h < 0) { _Error("directory",h);return; }
    _Reply("OK ");
    FSOBJECTINFO info;
    bool first = true;
    int32_t e;
    while ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0) continue;                                                       // (Too long a name.)
        if (strlen(reply) + strlen(info.name) * 2 + 16 >= LINE_SIZE) break;
        if (!first) strcat(reply,",");
        first = false;
        _AddText(info.isDirectory ? "D:%X:" : "F:%X:",info.size);
        _AddHex((uint8_t *)info.name,strlen(info.name));
    }
    FSCloseDirectory(h);
}

static void _Read(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset,count;
    if (!_Name(1,name) || !_Number(2,&offset) || !_Number(3,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t got = FSSeek(h,offset);
    if (got >= 0) got = FSRead(h,data,count);
    FSClose(h);
    if (got < 0 && got != FSERR_EOF) { _Error("read",got);return; }
    _Reply("OK ");
    _AddHex(data,got < 0 ? 0 : got);
}

static void _Write(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Name(1,name) || !_Number(2,&offset) || count < 0) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t done = FSSeek(h,offset);
    if (done >= 0) done = FSWrite(h,data,count);
    int32_t closed = FSClose(h);
    if (done != count) { _Error("write",done);return; }
    if (closed < 0) { _Error("close",closed);return; }
    _Reply("OK");
}

static void _Zero(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset,count;
    if (!_Name(1,name) || !_Number(2,&offset) || !_Number(3,&count)) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t done = FSSeek(h,offset);
    memset(data,0,MAX_DATA);
    while (done >= 0 && count > 0) {
        const uint32_t size = (count > MAX_DATA) ? MAX_DATA : count;
        done = FSWrite(h,data,size);
        if (done != (int32_t)size) done = -1;
        count -= size;
    }
    int32_t closed = FSClose(h);
    if (done < 0 || closed < 0) _Error("write",done); else _Reply("OK");
}

static void _NameCommand(int32_t (*action)(char *),const char *what) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t e = action(name);
    if (e < 0) _Error(what,e); else _Reply("OK");
}

static int32_t _DeleteAny(char *name) {                                             // A file, or an empty directory
    int32_t h = FSOpenDirectory(name);
    if (h >= 0) {                                                                   // It is a directory.
        FSCloseDirectory(h);
        return FSDeleteDirectory(name);
    }
    return FSDelete(name);
}

static void _Rename(void) {
    char from[FS_MAXFILENAMESIZE+1],to[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,from) || !_Name(2,to)) { _Error("names",0);return; }
    int32_t e = FSRename(from,to);
    if (e < 0) _Error("rename",e); else _Reply("OK");
}

// *******************************************************************************************
//
//                                      F256 commands
//
// *******************************************************************************************

static void _Registers(void) {
    F256GetRegisters();
    const uint8_t values[] = { c02.a,c02.x,c02.y,c02.s,c02.p };
    _Reply("OK");
    for (int i = 0;i < 5;i++) _AddText(" %02X",values[i]);
    _AddText(" %04X",c02.pc);_AddText(" %02X",F256ReadMemory(0));_AddText(" %02X",F256ReadMemory(1));
}

static void _SetRegister(void) {
    static const struct { const char *name;uint8_t *value; } bytes[] = {
        { "A",&c02.a },{ "X",&c02.x },{ "Y",&c02.y },{ "S",&c02.s },{ "P",&c02.p },{ NULL,NULL }
    };
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    char *r = arguments[1];
    for (char *p = r;*p != '\0';p++) *p = toupper(*p);
    bool found = false;
    F256GetRegisters();
    for (int i = 0;bytes[i].name != NULL;i++) if (strcmp(r,bytes[i].name) == 0) { *bytes[i].value = value;found = true; }
    if (strcmp(r,"PC") == 0) { c02.pc = value;c02.waiting = c02.stopped = false;found = true; }
    F256PutRegisters();
    if (strcmp(r,"MMU") == 0) { F256WriteMemory(0,value);found = true; }
    if (strcmp(r,"IO") == 0) { F256WriteMemory(1,value);found = true; }
    if (found) _Reply("OK"); else _Error("register",0);
}

static void _Peek(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = F256ReadMemory(address + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(void) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) F256WriteMemory(address + i,data[i]);
    _Reply("OK");
}

static void _Memory(void) {                                                         // The machine's, not the CPU's
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = F256ReadPhysical(address + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _SetMemory(void) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) F256WritePhysical(address + i,data[i]);
    _Reply("OK");
}

static void _IOPage(void) {
    uint32_t page,address,count;
    if (!_Number(1,&page) || !_Number(2,&address) || !_Number(3,&count) || page > 3 || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) {
        const uint16_t a = 0xC000 | ((address + i) & (TV_PAGE - 1));
        data[i] = (page == 0) ? F256PeekIO(a) : tinyVicky.page[page][a & (TV_PAGE - 1)];
    }
    _Reply("OK ");
    _AddHex(data,count);
}

static void _MMU(void) {
    _Reply("OK");_AddText(" %X ",F256GetLUT());
    for (int i = 0;i < 32;i++) data[i] = F256GetSlot(i >> 3,i & 7);
    _AddHex(data,32);
}

static void _Model(void) {
    static const char *replies[F256_MODELS] = { "OK K","OK J","OK K2","OK J2" };
    if (argumentCount > 1) F256SetModel((toupper(arguments[1][0]) == 'J' ? 1 : 0) + (arguments[1][1] == '2' ? 2 : 0));
    _Reply(replies[F256GetModel()]);
}

static void _Load(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    const int32_t h = FSOpenMode(name,FSMODE_READ),size = (h < 0) ? -1 : FSSize(h);
    uint8_t *program = (size < 1 || size > F256_RAM_SIZE * 2) ? NULL : malloc(size);
    const bool ok = program != NULL && FSRead(h,program,size) == size;
    if (h >= 0) FSClose(h);
    if (!ok) { free(program);_Error("read",h);return; }
    const char *error = F256StartProgram(name,program,size,true);
    if (error != NULL) _Error(error,0); else _Reply("OK");
}

static void _Type(void) {
    if (argumentCount > 1) {
        const int count = _Bytes(1,data,MAX_DATA - 1);
        if (count < 0) { _Error("text",0);return; }
        data[count] = 0;
        F256TypeText((const char *)data);
    }
    _Reply("OK");_AddText(" %X",F256IsTyping());
}

static void _Mouse(void) {
    uint32_t x,y,buttons = 0;
    if (!_Number(1,&x) || !_Number(2,&y) || (argumentCount > 3 && !_Number(3,&buttons))) { _Error("arguments",0);return; }
    F256MouseMoved((int16_t)x,(int16_t)y,0,buttons);
    _Reply("OK");
}

static void _Joystick(void) {
    uint32_t n,buttons;
    if (!_Number(1,&n) || !_Number(2,&buttons) || n >= F256_JOYSTICKS) { _Error("arguments",0);return; }
    F256SetJoystick(n,buttons);
    _Reply("OK");
}

/**
 * @brief      Hold a SNES pad's buttons.
 */
static void _Pad(void) {
    uint32_t n,buttons;
    if (!_Number(1,&n) || !_Number(2,&buttons) || n >= F256_PADS) { _Error("arguments",0);return; }
    F256SetPad(n,buttons);
    _Reply("OK");
}

static void _Report(void) {                                                         // As if from a device plugged in
    static uint8_t report[MAX_REPORT];
    uint32_t id;
    int count = (argumentCount > 3) ? _Bytes(3,report,MAX_REPORT) : 0;
    if (argumentCount < 3 || !_Number(2,&id) || count < 0) { _Error("arguments",0);return; }
    USBREPORT r = { .type = arguments[1][0],.device = 90 + (id & 7),.vid = id >> 16,.pid = id,.data = report,.length = count };
    USBPretend(&r);
    _Reply("OK");
}

static void _Keys(void) {
    uint32_t modifiers;
    int count = (argumentCount > 2) ? _Bytes(2,data,6) : 0;
    if (!_Number(1,&modifiers) || count < 0) { _Error("arguments",0);return; }
    KBDHoldKeys(modifiers,data,count);
    _Reply("OK");
}

//
//      PROFILE <us> <core> starts it, and PROFILE 0 <n> gets the addresses from the nth (none at the end).
//
static void _Profile(void) {
    #ifndef RUNTIME
    uint32_t us,from = 0;
    if (!_Number(1,&us)) { _Error("arguments",0);return; }
    _Reply("OK");
    _Number(2,&from);
    if (us != 0) { COMStartProfile(from & 1,us);return; }
    const uint32_t *where;
    const int count = COMGetProfile(&where);
    for (int i = 0;i < 400 && from + i < (uint32_t)count;i++) _AddText(" %X",where[from + i]);
    #else
    _Error("only on the board",0);
    #endif
}

static void _Network(void) {
    uint32_t in;
    if (_Number(1,&in)) NETPretendCable(in != 0);
    _Reply("OK");_AddText(" %X ",NETGetState());strcat(reply,NETGetAddress());
}

static void _C816(void) {
    uint32_t n;
    if (argumentCount > 1 && _Number(1,&n)) F256SetC816(n != 0);
    _Reply("OK");_AddText(" %X",F256GetC816());
}

static void _Speed(void) {
    uint32_t n;
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > F256_MAX_SPEED) { _Error("arguments",0);return; }
        F256SetSpeed(n);
    }
    _Reply("OK");_AddText(" %X",F256GetSpeed());
}

static void _Run(void) {
    uint32_t frames;
    if (!_Number(1,&frames)) { _Error("arguments",0);return; }
    F256RunFrames(frames);
    F256DrawNextFrame();                                                              // (So a picture is of now.)
    _Reply("OK");
}

static void _Reset(void) {
    uint32_t hard = 0;
    _Number(1,&hard);
    F256Reset(hard != 0);
    _Reply("OK");
}

static void _Card(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t size;
    if (argumentCount > 1) {
        const char kind = toupper(arguments[1][0]);
        if (argumentCount < 3) name[0] = '\0'; else if (!_Name(2,name)) { _Error("name",0);return; }
        if (kind == '-') F256EjectCard();
        else if (kind == 'D') { if (!F256InsertDirectory(name)) { _Error("directory",0);return; } }
        else {
            const int32_t e = (kind != 'N') ? 0 : _Number(3,&size) ? F256NewCard(name,size) : FSERR_SYSTEM;
            if (e < 0) { _Error("new",e);return; }
            if (!F256InsertCard(name)) { _Error("open",0);return; }
        }
    }
    const char *now = F256GetCard();
    _Reply(now[0] == '\0' ? "OK - " : F256IsDirectoryCard() ? "OK D " : "OK C ");
    _AddHex((const uint8_t *)now,strlen(now));
}

static void _Cartridge(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount > 1) {
        if (arguments[1][0] == '-') F256RemoveCartridge();
        else if (!_Name(1,name) || !F256InsertCartridge(name)) { _Error("open",0);return; }
    }
    _Reply("OK ");
    _AddHex((const uint8_t *)F256GetCartridge(),strlen(F256GetCartridge()));
}

static void _Statistics(void) {
    const F256STATISTICS *s = F256GetStatistics();
    snprintf(reply,LINE_SIZE,"OK %llX %llX %llX %X %X %X",(unsigned long long)COMClockMicroseconds(),
             (unsigned long long)s->cycles,(unsigned long long)s->busy,(unsigned)s->frames,(unsigned)s->drawn,
             (unsigned)COMGetFreeSystemMemory());
}

static void _Sound(void) {
    static int16_t samples[SOUND_RECENT * 2];
    SNDGetRecent(samples);
    _Reply("OK ");
    _AddHex((const uint8_t *)samples,sizeof(samples));
}

static void _Tasks(void) {
    static COMTASKTIME tasks[24];
    int count = COMGetTaskTimes(tasks,24);
    _Reply("OK ");
    for (int i = 0;i < count;i++) {
        for (char *p = tasks[i].name;*p != '\0';p++) if (*p == ' ' || *p == ',' || *p == ':') *p = '_';
        int n = strlen(reply);
        snprintf(reply + n,LINE_SIZE - n,"%s%s:%d:%X",i ? "," : "",tasks[i].name,tasks[i].core,(unsigned)tasks[i].us);
    }
}

//
//      A line of the display, as runs of a colour : most are the same as the one above, or have
//      few, so a picture is quick to send.
//
static void _Line(void) {
    uint32_t y;
    if (!_Number(1,&y) || y >= DSP_HEIGHT) { _Error("line",0);return; }
    static const uint8_t *fb = NULL;
    if (y == 0 || fb == NULL) fb = DSPGetFrameBuffer();                             // (It waits for lines being drawn.)
    if (fb == NULL) { _Error("no display",0);return; }
    const uint8_t *p = fb + y * DSP_STRIDE;
    if (y > 0 && memcmp(p,p - DSP_STRIDE,DSP_STRIDE) == 0) { _Reply("OK =");return; }
    _Reply("OK ");
    char *out = reply + 3;
    for (int x = 0;x < DSP_WIDTH && out - reply < LINE_SIZE - 16;) {
        int start = x;
        const uint8_t *c = p + x * 3;
        while (x < DSP_WIDTH && memcmp(p + x * 3,c,3) == 0) x++;
        out += sprintf(out,"%03X%02X%02X%02X",x - start,c[2],c[1],c[0]);
    }
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static bool waiting = false;                                                        // For the ROMs : there is no machine
void CTLSetWaiting(bool on) { waiting = on; }

static bool _IsForFiles(const char *word) {
    static const char *words[] = { "HELLO","BYE","DIR","READ","WRITE","ZERO","CREATE","DELETE","MKDIR","RENAME","LINE" };
    for (unsigned i = 0;i < sizeof(words) / sizeof(words[0]);i++) if (strcmp(word,words[i]) == 0) return true;
    return false;
}

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < 4) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK F256CONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (waiting && strcmp(word,"STATUS") == 0) { _Reply("OK 1 0 0");                 // Paused
    } else if (waiting && !_IsForFiles(word)) { _Error("it is waiting for its ROMs",0);
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) { _Reply("OK");_AddText(" %d",F256IsPaused());_AddText(" %X",F256FramesLeft());_AddText(" %X",F256GetFrameCount()); }
    else if (strcmp(word,"DIR") == 0) _Dir();
    else if (strcmp(word,"READ") == 0) _Read();
    else if (strcmp(word,"WRITE") == 0) _Write();
    else if (strcmp(word,"ZERO") == 0) _Zero();
    else if (strcmp(word,"CREATE") == 0) _NameCommand(FSCreate,"create");
    else if (strcmp(word,"DELETE") == 0) _NameCommand(_DeleteAny,"delete");
    else if (strcmp(word,"MKDIR") == 0) _NameCommand(FSCreateDirectory,"mkdir");
    else if (strcmp(word,"RENAME") == 0) _Rename();
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek();
    else if (strcmp(word,"POKE") == 0) _Poke();
    else if (strcmp(word,"MEM") == 0) _Memory();
    else if (strcmp(word,"SETMEM") == 0) _SetMemory();
    else if (strcmp(word,"IO") == 0) _IOPage();
    else if (strcmp(word,"MMU") == 0) _MMU();
    else if (strcmp(word,"MODEL") == 0) _Model();
    else if (strcmp(word,"RESET") == 0) _Reset();
    else if (strcmp(word,"CARD") == 0) _Card();
    else if (strcmp(word,"CART") == 0) _Cartridge();
    else if (strcmp(word,"LOAD") == 0) _Load();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"MOUSE") == 0) _Mouse();
    else if (strcmp(word,"JOY") == 0) _Joystick();
    else if (strcmp(word,"PAD") == 0) _Pad();
    else if (strcmp(word,"PAUSE") == 0) { F256Pause(true);F256DrawNextFrame();_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { F256Pause(false);_Reply("OK"); }
    else if (strcmp(word,"RUN") == 0) _Run();
    else if (strcmp(word,"C816") == 0) _C816();
    else if (strcmp(word,"SPEED") == 0) _Speed();
    else if (strcmp(word,"REPORT") == 0) _Report();
    else if (strcmp(word,"NETWORK") == 0) _Network();
    else if (strcmp(word,"KEYS") == 0) _Keys();
    else if (strcmp(word,"PROFILE") == 0) _Profile();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (strcmp(word,"SOUND") == 0) _Sound();
    else if (strcmp(word,"TASKS") == 0) _Tasks();
    else if (strcmp(word,"LINE") == 0) _Line();
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(void) {
    uint32_t start = COMClock();
    int c;
    if (command == NULL) {
        char *lines = malloc(LINE_SIZE * 2 + MAX_DATA);
        if (lines == NULL) return;
        command = lines;reply = lines + LINE_SIZE;data = (uint8_t *)(lines + LINE_SIZE * 2);
    }
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                _Execute();
                lastCommand = COMClock();                                           // (Afterwards, as some take a while.)
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}
