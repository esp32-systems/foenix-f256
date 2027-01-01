// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debug.c
//      Purpose :   What the debugger shows of the F256.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Its pages are the machine's memory in pieces of 64K (20 of them), then the four I/O pages.
//

#include "f256.h"
#include "tinyvicky_module.h"
#include "debug.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"

#define MEMORY_PAGES    ((int)(F256PhysicalSize() >> 16))

static uint8_t _ReadPage(int page,uint16_t offset) {
    if (page < MEMORY_PAGES) return F256ReadPhysical((page << 16) | offset);
    return tinyVicky.page[page - MEMORY_PAGES][offset & (TV_PAGE - 1)];
}

static const char *_PageName(int page) {
    static char name[24];
    if (page < MEMORY_PAGES) snprintf(name,sizeof(name),"Memory $%02X0000",page);
    else snprintf(name,sizeof(name),"I/O page %d",page - MEMORY_PAGES);
    return name;
}

/**
 * @brief      Its own lines : 1 to 3 have room for 9 characters, and the others 17.
 */
static void _Info(int line,char *buffer) {
    const TVDISPLAY *d = &tinyVicky.display;
    const int lut = F256GetLUT();
    switch (line) {
        case 0: sprintf(buffer,"LUT\t%d\tIO\t%02X",lut,F256ReadMemory(1));break;
        case 1: sprintf(buffer,"LN\t%d",tinyVicky.line);break;
        case 2: sprintf(buffer,"INT\t%02X%02X",F256PeekIO(0xD660),F256PeekIO(0xD661));break;
        case 3: sprintf(buffer,"MC\t%02X%02X",d->control[0],d->control[1]);break;
        case 4: sprintf(buffer,"S0\t%02X %02X %02X %02X",F256GetSlot(lut,0),F256GetSlot(lut,1),F256GetSlot(lut,2),F256GetSlot(lut,3));break;
        case 5: sprintf(buffer,"S4\t%02X %02X %02X %02X",F256GetSlot(lut,4),F256GetSlot(lut,5),F256GetSlot(lut,6),F256GetSlot(lut,7));break;
        case 6: sprintf(buffer,"LAY\t%02X %02X",d->control[2],d->control[3]);break;
    }
}

static void _Reset(void) { F256Reset(false); }

void DEBInitialise(void) {
    DBGSetMachine(F256ReadMemory,_Info,_Reset);
    DBGSetPages(_ReadPage,MEMORY_PAGES + 4,0);DBGSetPageName(_PageName);
}

#else
void DEBInitialise(void) { }
#endif
