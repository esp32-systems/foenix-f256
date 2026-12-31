// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_cartridge.c
//      Purpose :   What is in the expansion socket : a cartridge, or 256K of RAM.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A cartridge is a file of up to 256K, which is seen from $100000. The kernel looks at the start of each of its
//      8K blocks for a program's header ($F2 $56).
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "f256_local.h"
#include "storage_module.h"

static char cartridge[FS_MAXFILENAMESIZE * 2 + 1] = "";
static F256EXPANSION expansion = F256_NOTHING;

static void _Set(F256EXPANSION what) {
    expansion = what;
    if (what != F256_CARTRIDGE) { cartridge[0] = '\0';memset(F256Physical() + F256_EXPANSION,what == F256_NOTHING ? 0xFF : 0,F256_EXPANSION_SIZE); }
    F256SetExpansionWrite(what == F256_EXTRA_RAM,what != F256_NOTHING);
}

/**
 * @brief      Have nothing there, or RAM.
 */
void F256SetExpansion(F256EXPANSION what) { if (what != F256_CARTRIDGE && what != expansion) _Set(what); }
F256EXPANSION F256GetExpansion(void) { return expansion; }

/**
 * @brief      Put a cartridge in. The machine should be reset.
 *
 * @return     false if it can't be read.
 */
bool F256InsertCartridge(const char *name) {
    char fileName[sizeof(cartridge)];
    snprintf(fileName,sizeof(fileName),"%s",name);
    const int32_t file = FSOpenMode(fileName,FSMODE_READ);
    if (file < 0) return false;
    uint8_t *to = F256Physical() + F256_EXPANSION;
    memset(to,0xFF,F256_EXPANSION_SIZE);
    const bool ok = FSRead(file,to,F256_EXPANSION_SIZE) > 0;
    FSClose(file);
    _Set(ok ? F256_CARTRIDGE : F256_NOTHING);
    if (ok) strcpy(cartridge,fileName);
    return ok;
}

void F256RemoveCartridge(void) { if (expansion == F256_CARTRIDGE) _Set(F256_NOTHING); }
const char *F256GetCartridge(void) { return cartridge; }
