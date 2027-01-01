// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   The settings, and keeping them in a file on the storage.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is f256.cfg : a line for each, its name and value. A line that isn't known, or a value that
//      can't be, is ignored. It is written when the menu closes, if something was changed. The command
//      line's options are used after it is read. (From the Spectrum Next emulator's next_settings.c.)
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "input.h"
#include "f256_module.h"
#include "network_module.h"
#include "sound_module.h"
#include "storage_module.h"

#ifdef RUNTIME
#define FILE_NAME       "/f256.cfg"
#else
#define FILE_NAME       "/foenix-f256/f256.cfg"                                              // The rest of the card is for other things.
#endif
#define FILE_SIZE       (1024)                                                      // The most that is read
#define USUAL_VOLUME    (70)

static int volume = USUAL_VOLUME;

int SETGetVolume(void) { return volume; }
void SETSetVolume(int percent) { volume = percent;SNDSetVolume(percent); }

static int _GetSpeed(void) { return F256GetSpeed() == 0; }
static void _SetSpeed(int n) { F256SetSpeed(n ? 0 : 1); }
static int _GetC816(void) { return F256GetC816(); }
static void _SetC816(int n) { F256SetC816(n != 0); }
static int _GetModel(void) { return F256GetModel(); }
static void _SetModel(int n) { F256SetModel(n); }
static int _GetCore(void) { return F256GetCore(); }
static void _SetCore(int n) { F256SetCore(n); }
static int _GetRAM(void) { return F256GetExpansion() == F256_EXTRA_RAM; }
static void _SetRAM(int n) { if (n) F256SetExpansion(F256_EXTRA_RAM); }
static int _GetSIDs(void) { return F256IsSID8580(); }
static void _SetSIDs(int n) { F256SetSID8580(n != 0); }
static int _GetSwitches(void) { return F256GetSwitches(); }
static void _SetSwitches(int n) { F256SetSwitches(n); }
static int _GetScaled(void) { return F256IsScaled(); }
static void _SetScaled(int n) { F256SetScaled(n != 0); }
static int _GetNetwork(void) { return NETIsOn(); }
static void _SetNetwork(int n) { NETSetOn(n != 0); }

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "flatout",0,1,_GetSpeed,_SetSpeed },
    { "c816",0,1,_GetC816,_SetC816 },                                               // A 65C816, not a 65C02
    { "model",0,F256_MODELS - 1,_GetModel,_SetModel },                              // F256K, F256Jr, F256K2, F256Jr2
    { "core",0,F256_CORE_2X,_GetCore,_SetCore },                                    // 1 and 2 are 1x and 2x
    { "expansion",0,1,_GetRAM,_SetRAM },                                            // 256K of RAM in it
    { "sid8580",0,1,_GetSIDs,_SetSIDs },
    { "switches",0,255,_GetSwitches,_SetSwitches },                                 // Those that are on
    { "volume",0,100,SETGetVolume,SETSetVolume },
    { "scaled",0,1,_GetScaled,_SetScaled },
    { "firstpad",0,F256_PADS - 1,INPGetFirstPad,INPSetFirstPad },                    // Which is player 1
    { "network",0,1,_GetNetwork,_SetNetwork },                                      // On
    { "zone",0,NET_ZONES - 1,NETGetZone,NETSetZone }                                // Its number, in clock.c
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

/**
 * @brief      Read the settings, if there are any. The storage must have been started.
 */
void SETLoad(void) {
    char data[FILE_SIZE+1],card[FS_MAXFILENAMESIZE+1] = "";
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0) return;
    int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) {
        char *value = strchr(line,' ');
        if (value == NULL) continue;
        *value++ = '\0';
        const int number = atoi(value);
        if (strcmp(line,"card") == 0) snprintf(card,sizeof(card),"%s",value);
        if (strcmp(line,"card2") == 0 && value[0] != '\0' && !F256InsertSecondCard(value)) LOG("There is no card %s",value);
        if (strcmp(line,"cartridge") == 0 && value[0] != '\0' && !F256InsertCartridge(value)) LOG("There is no cartridge %s",value);
        for (int i = 0;i < SETTINGS;i++)
            if (strcmp(line,settings[i].name) == 0 && number >= settings[i].low && number <= settings[i].high) settings[i].set(number);
    }
    if (card[0] != '\0' && !F256InsertCard(card) && !F256InsertDirectory(card)) LOG("There is no card %s",card);
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,settings[i].get());
    size += snprintf(data + size,sizeof(data) - size,"card %s\ncard2 %s\ncartridge %s\n",F256GetCard(),F256GetSecondCard(),F256GetCartridge());
    if (size >= (int)sizeof(data)) return false;
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    bool ok = FSWrite(h,data,size) == size;
    return FSClose(h) >= 0 && ok;
}
