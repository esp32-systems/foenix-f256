// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Foenix F256.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the F256 in real time. Print Screen opens its menu, Ctrl and Escape reset it, Ctrl and F12 are
//      turbo, and Scroll Lock stops it, in the debugger (the runtime's -debug starts it stopped).
//
//      In the runtime, these options can be given too (help.txt) :
//
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -model <name>       k, jr, k2 or jr2 : an F256K, F256Jr, F256K2 or F256Jr2
//          -core <1 or 2>      The CPU at 6.3MHz or 12.6MHz. Usually it is 2 in the last two
//          -c816               Have a 65C816, not a 65C02
//          -switches <hex>     The DIP switches that are on
//          -expansion          Have 256K of RAM in the expansion socket
//          -cart <file>        Or a cartridge, on the storage
//          -sd <name>          An SD card : an image on the storage, or a directory of it
//          -sd2 <image>        The card inside an F256K2 or Jr2
//          -newsd <image> <MB> Make an empty one, and use it
//          -flash <block> <file>   Put a file (on the PC) in the flash, from this block (hex, $40-$7F)
//          -load <file>        Start a program (on the PC) once BASIC is ready : .pgz .pgx .kup or .bas
//          -type <text>        Type this once BASIC is ready. \n is RETURN
//          -test <file>        Put a program (on the PC) in memory before anything runs, and start it
//                              instead of the kernel : its first two bytes are the address. It ends with STP
//          -testat <hex>       Where to start it, if not at that address
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -wav <file>         Record the sound (on the PC) instead of playing it : exact at any speed
//          -dump <file>        Save memory when it closes : 64K as the CPU sees it, then all the RAM, then
//                              the screen's characters and colours, 8K each
//

#include "f256.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif
#include "tinyvicky_module.h"
#include "cpu65c02.h"
#include "input.h"
#include "menu.h"
#include "debug.h"
#include <string.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#endif

#define FLAT_OUT_US     (14000)

static int speed = -1;                                                              // -speed
static uint32_t framesWanted = 0;                                                   // -frames, 0 for no limit
static const char *pictureFile = NULL;                                              // -screenshot
static int testStart = -1;                                                          // -start
static const char *testFile = NULL,*dumpFile = NULL;                                // -test, -dump
static const char *programFile = NULL,*typeText = NULL;                             // -load, -type

//
//      The firmware : 8K files, and which block of the flash each goes in, as the release's bulkgen1.csv has them.
//      It starts with the kernel and SuperBASIC. The others are its other commands.
//
static ROMFILE firmware[] = {
    { "3b.bin",8192 },{ "3c.bin",8192 },{ "3d.bin",8192 },{ "3e.bin",8192 },{ "3f.bin",8192 }, // The kernel
    { "sb01.bin",8192 },{ "sb02.bin",8192 },{ "sb03.bin",8192 },{ "sb04.bin",8192 }, // SuperBASIC
    { "xdev.bin",8192,true },{ "dos.bin",8192,true },{ "pexec.bin",8192,true },{ "fcartld.bin",8192,true },
    { "help.bin",8192,true },{ "docs_superbasic1.bin",8192,true },{ "docs_superbasic2.bin",8192,true },
    { "docs_superbasic3.bin",8192,true },{ "docs_superbasic4.bin",8192,true },{ "wget.bin",4191,true },
    { "fm.00",8192,true },{ "fm.01",8192,true },{ "fm.02",8192,true },{ "fm.03",8192,true },
    { "fm.04",8192,true },{ "fm.05",8192,true },{ "fm.06",8192,true },{ "fm.07",8192,true },
    { "mless01.bin",8192,true },{ "mless02.bin",8192,true },{ "mless03.bin",8192,true },{ "mless04.bin",8192,true },
    { "sb03-gen2.bin",8192,true },{ "sb04-gen2.bin",8192,true },                    // SuperBASIC's for the K2 and Jr2, which are
    { NULL }                                                                        // called sb03.bin and sb04.bin too.
};
static const uint8_t firmwareBlock[] = {
    0x3B,0x3C,0x3D,0x3E,0x3F, 2,3,4,5, 1,6,7,8, 0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,
    0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17, 0x18,0x19,0x1A,0x1B, 4,5
};
#define SECOND_FIRMWARE (31)                                                        // The first that is only for those

/**
 * @brief      Read a file of the PC's.
 *
 * @return     It, to be freed, or NULL
 */
static uint8_t *_ReadFile(const char *name,int most,int *size) {
    FILE *f = fopen(name,"rb");
    if (f == NULL) { LOG("Can't read %s",name);return NULL; }
    uint8_t *data = malloc(most);
    *size = (data == NULL) ? 0 : fread(data,1,most,f);
    fclose(f);
    return data;
}

static bool _InsertCard(const char *name) {
    if (F256InsertCard(name) || F256InsertDirectory(name)) return true;
    LOG("Can't use %s as an SD card",name);
    return false;
}

/**
 * @brief      -model : its name, without the F256.
 */
static bool _SetModel(const char *name) {
    for (int i = 0;i < F256_MODELS;i++) if (strcasecmp(F256GetModelName(i) + 4,name) == 0) { F256SetModel(i);return true; }
    LOG("There is no model %s",name);
    return false;
}

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 *
 * @return     false if something it names can't be used.
 */
static bool _Options(void) {
    bool ok = true;
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-c816") == 0) F256SetC816(true);
        if (strcmp(option,"-expansion") == 0) F256SetExpansion(F256_EXTRA_RAM);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (value == NULL) continue;
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-model") == 0) ok = _SetModel(value) && ok;
        if (strcmp(option,"-core") == 0) F256SetCore(atoi(value) == 2 ? F256_CORE_2X : F256_CORE_1X);
        if (strcmp(option,"-sd2") == 0 && !F256InsertSecondCard(value)) { LOG("Can't read %s",value);ok = false; }
        if (strcmp(option,"-switches") == 0) F256SetSwitches(strtol(value,NULL,16));
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-cart") == 0 && !F256InsertCartridge(value)) { LOG("Can't read %s",value);ok = false; }
        if (strcmp(option,"-sd") == 0) ok = _InsertCard(value) && ok;
        if (strcmp(option,"-newsd") == 0 && COMArgument(i + 2) != NULL) {
            const int error = F256NewCard(value,atoi(COMArgument(i + 2)));
            if (error != 0) { LOG("Can't make %s (%d)",value,error);ok = false; } else ok = _InsertCard(value) && ok;
        }
        if (strcmp(option,"-test") == 0) testFile = value;
        if (strcmp(option,"-testat") == 0) testStart = strtol(value,NULL,16);
        if (strcmp(option,"-load") == 0) programFile = value;
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-wav") == 0 && !F256StartRecording(value)) { LOG("Can't write %s",value);ok = false; }
    }
    return ok;
}

/**
 * @brief      -flash : after the firmware, so that it can be instead of some of it.
 */
static bool _FlashOptions(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        if (strcmp(COMArgument(i),"-flash") != 0 || COMArgument(i + 1) == NULL || COMArgument(i + 2) == NULL) continue;
        int size;
        uint8_t *data = _ReadFile(COMArgument(i + 2),F256_FLASH_SIZE,&size);
        if (data == NULL) return false;
        F256LoadFlash(strtol(COMArgument(i + 1),NULL,16) & 0x3F,data,size);
        free(data);
    }
    return true;
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    F256DrawNextFrame();                                                              // (It may not have been drawn.)
    F256RunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Type -type's text, in which \\n is RETURN.
 */
static void _Type(void) {
    char *text = strdup(typeText),*to = text;
    for (const char *p = typeText;*p != '\0';p++) {
        if (p[0] == '\\' && p[1] == 'n') { *to++ = '\n';p++; } else *to++ = *p;
    }
    *to = '\0';
    F256TypeText(text);
    free(text);
}

/**
 * @brief      Start -test's program. All the CPU's memory is RAM then, but for the I/O.
 *
 * @return     false if it can't be read.
 */
static bool _StartTest(void) {
    int size;
    uint8_t *data = _ReadFile(testFile,0x10002,&size);
    if (data == NULL || size < 3) { free(data);return false; }
    const int address = data[0] | (data[1] << 8);
    F256WriteMemory(0,0x80);F256WriteMemory(15,7);F256WriteMemory(0,0);
    for (int i = 2;i < size && address + i - 2 < 0x10000;i++) F256WritePhysical(address + i - 2,data[i]);
    F256GetRegisters();
    c02.pc = (testStart < 0) ? address : testStart;c02.s = 0xFF;
    F256PutRegisters();
    free(data);
    return true;
}

/**
 * @brief      Save memory, for -dump.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(F256ReadMemory(a),f);
    for (int a = 0;a < (F256IsSecond() ? F256_RAM_SIZE_2 : F256_RAM_SIZE);a++) fputc(F256ReadPhysical(a),f);
    fwrite(tinyVicky.page[2],1,TV_PAGE,f);fwrite(tinyVicky.page[3],1,TV_PAGE,f);
    return fclose(f) == 0;
}

/**
 * @brief      Put the firmware in the flash, from the storage.
 */
static bool _LoadFirmware(void) {
    CTLSetWaiting(true);
    if (!ROMLoad("foenix-f256",firmware,CTLUpdate)) return false;
    for (int i = 0;firmware[i].name != NULL;i++) {
        if (firmware[i].data != NULL) {
            if (i < SECOND_FIRMWARE) F256LoadFlash(firmwareBlock[i],firmware[i].data,firmware[i].size);
            else F256LoadSecondFlash(firmwareBlock[i],firmware[i].data,firmware[i].size);
        }
        ROMFree(&firmware[i]);
    }
    CTLSetWaiting(false);
    return true;
}

/**
 * @brief      Load -load's program.
 */
static bool _LoadProgram(void) {
    int size;
    uint8_t *data = _ReadFile(programFile,F256_RAM_SIZE * 2,&size);
    if (data == NULL) return false;
    const char *error = F256StartProgram(programFile,data,size,true);
    if (error != NULL) LOG("%s : %s",programFile,error);
    return error == NULL;
}

/**
 * @brief      Run the F256.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    NETInitialise();
    if (!F256Initialise()) {
        LOG("Not enough memory");
        #ifndef RUNTIME
        LOG("Internal : %d free, %d in one piece",(int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                                                  (int)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        #endif
        return 1;
    }
    INPInitialise();
    DEBInitialise();
    SETSetVolume(SETGetVolume());
    SETLoad();
    if (!_Options()) return 1;
    if ((testFile == NULL && !_LoadFirmware()) || !_FlashOptions()) return 1;
    F256Reset(true);
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    if (speed >= 0) F256SetSpeed(speed);
    if (testFile != NULL && !_StartTest()) return 1;
    if (programFile != NULL && !_LoadProgram()) return 1;
    if (typeText != NULL) _Type();
    LOG("Foenix F256 started");
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from the PC
        if (MENUpdate()) { COMUpdate();continue; }
        bool enough = false;
        const uint64_t start = COMClockMicroseconds();
        while (F256Update()) {                                                       // Flat out, COMUpdate() waits for the
            enough = framesWanted != 0 && F256GetFrameCount() >= framesWanted;       // display on the PC : do many first.
            if (enough || F256GetSpeed() != 0 || (testFile != NULL && F256IsStopped()) ||
                COMClockMicroseconds() - start >= FLAT_OUT_US) break;
        }
        if (enough) break;
        INPUpdate();
        if (INPResetWanted()) F256Reset(true);
        if (INPTurboWanted()) F256SetSpeed(F256GetSpeed() == 1 ? 0 : 1);
        if (testFile != NULL && F256IsStopped()) break;
        COMUpdate();
    }
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    if (testFile != NULL) {
        F256GetRegisters();
        LOG("%s at $%04X",F256IsStopped() ? "Stopped" : "Still running",c02.pc);
    }
    F256Close();
    return 0;
}
