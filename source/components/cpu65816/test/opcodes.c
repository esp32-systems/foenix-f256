// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      opcodes.c
//      Purpose :   Runs the tests that opcodes.py gives it, one instruction each, and compares.
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu65816.h"

static uint8_t memory[0x1000000];
#define C816_READ(a)        (memory[a])
#define C816_WRITE(a,d)     { memory[a] = (d); }
#include "c816_execute.h"

static void _Set(const unsigned *r) {
    memset(&c816,0,sizeof(c816));
    c816.pc = r[0];c816.s = r[1];c816.p = r[2];c816.a = r[3];c816.x = r[4];c816.y = r[5];
    c816.dbr = r[6];c816.d = r[7];c816.pbr = r[8];c816.e = r[9] != 0;
    if (c816.e) c816.s = 0x100 | (c816.s & 0xFF);                                   // (The tests leave that to the CPU.)
    c816.breakAddress[0] = c816.breakAddress[1] = -1;
}
static void _Read(unsigned *r) {
    r[0] = c816.pc;r[1] = c816.s;r[2] = c816.p;r[3] = c816.a;r[4] = c816.x;r[5] = c816.y;
    r[6] = c816.dbr;r[7] = c816.d;r[8] = c816.pbr;r[9] = c816.e;
}
static int _Run(int cycles) {
    const int opcode = memory[(c816.pbr << 16) | c816.pc];
    int took = C816Execute(1);
    while ((opcode == 0x44 || opcode == 0x54) && took < cycles) took += C816Execute(1); // A block move, a byte each time
    return took;
}

#define REGISTERS   (10)
#define MOST        (8192)                                                           // Bytes of memory

typedef struct {
    unsigned r[REGISTERS];                                                          // PC S P A X Y DBR D PBR E
    int count;
    unsigned address[MOST],value[MOST];
} STATE;

static const char *names[REGISTERS] = { "PC","S","P","A","X","Y","DBR","D","PBR","E" };

static void _Get(STATE *s) {
    bool ok = true;
    for (int i = 0;i < REGISTERS;i++) ok &= scanf("%u",&s->r[i]) == 1;
    ok &= scanf("%d",&s->count) == 1 && s->count <= MOST;
    for (int i = 0;ok && i < s->count;i++) ok = scanf("%u %u",&s->address[i],&s->value[i]) == 2 && s->address[i] < sizeof(memory);
    if (!ok) { printf("The tests can't be read\n");exit(1); }
}

int main(void) {
    static STATE before,after;
    char name[64];
    int cycles,tests = 0,failed = 0,timing = 0;
    int bad[256] = { 0 },badTime[256] = { 0 };
    while (scanf("%63s %d",name,&cycles) == 2) {
        _Get(&before);_Get(&after);
        for (int i = 0;i < before.count;i++) memory[before.address[i]] = before.value[i];
        _Set(before.r);
        const int took = _Run(cycles);
        unsigned r[REGISTERS] = { 0 };
        _Read(r);
        const int opcode = strtol(name,NULL,16) & 255;
        bool ok = true;
        for (int i = 0;i < REGISTERS;i++) {
            if (r[i] == after.r[i]) continue;
            ok = false;
            if (bad[opcode] < 2) printf("%s : %s is %X, not %X\n",name,names[i],r[i],after.r[i]);
        }
        for (int i = 0;i < after.count;i++) {
            if (memory[after.address[i]] == after.value[i]) continue;
            ok = false;
            if (bad[opcode] < 2) printf("%s : %06X has %02X, not %02X\n",name,after.address[i],memory[after.address[i]],after.value[i]);
        }
        if (took != cycles) {
            if (badTime[opcode]++ == 0) printf("%s : %d cycles, not %d\n",name,took,cycles);
            timing++;
        }
        for (int i = 0;i < before.count;i++) memory[before.address[i]] = 0;
        for (int i = 0;i < after.count;i++) memory[after.address[i]] = 0;
        tests++;
        if (!ok) { failed++;bad[opcode]++; }
    }
    int opcodes = 0;
    for (int i = 0;i < 256;i++) opcodes += bad[i] != 0;
    printf("%d tests : %d failed, of %d opcodes. %d took another number of cycles\n",tests,failed,opcodes,timing);
    return failed != 0;
}
