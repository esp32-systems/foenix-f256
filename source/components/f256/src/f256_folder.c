// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      f256_folder.c
//      Purpose :   A directory of the storage, as an SD card (on the PC).
//      Date :      31st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The kernel has its own FAT32, and reads blocks. So the whole directory, and those in it, are read when the
//      card goes in, and made into a card of 1GB in memory, of which only the parts that are used are there. A
//      moment after the F256 last wrote to it, it is looked through, and files that are different are written back.
//      A file that the F256 has deleted is deleted.
//
//      What the PC changes afterwards isn't seen until the card is put in again.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include "f256_local.h"
#include "storage_module.h"

#ifndef RUNTIME

bool F256FolderOpen(const char *name,uint32_t *blocks) { return false; }             // There isn't the memory for it.
void F256FolderClose(void) { }
bool F256FolderRead(uint32_t block,uint8_t *data) { return false; }
bool F256FolderWrite(uint32_t block,const uint8_t *data) { return false; }
void F256FolderSync(void) { }

#else

#define BLOCK           (512)
#define MEGABYTES       (1024)
#define PIECE           (128)                                                       // Blocks allocated at once
#define PIECES          (MEGABYTES * 2048 / PIECE)
#define MOST_FILE       (64 * 1024 * 1024)
#define MOST_ALL        (512 * 1024 * 1024)                                         // Of files altogether
#define MOST_DEEP       (8)                                                         // Directories in directories
#define PATH            (512)
#define NO_MORE         (0x0FFFFFF8)                                                // The end of a file's clusters
#define DIRECTORY       (0x10)                                                      // Its attribute
#define LONG_NAME       (0x0F)

typedef struct {
    char *path;                                                                     // From the directory
    uint32_t size,sum;
    bool isDirectory,seen;
} KNOWN;                                                                            // A file, as it is on the PC

static uint8_t **pieces = NULL;
static char top[PATH];
static uint32_t partition,firstFAT,fatSize,firstData,perCluster,nextCluster;        // In blocks, but for the last
static KNOWN *known = NULL;
static int knownCount = 0,knownSpace = 0;
static uint32_t total = 0;

// *******************************************************************************************
//
//                                          The blocks
//
// *******************************************************************************************

bool F256FolderRead(uint32_t block,uint8_t *data) {
    const uint8_t *p = pieces[block / PIECE];
    if (p == NULL) memset(data,0,BLOCK); else memcpy(data,p + (block % PIECE) * BLOCK,BLOCK);
    return true;
}

bool F256FolderWrite(uint32_t block,const uint8_t *data) {
    uint8_t **p = &pieces[block / PIECE];
    if (*p == NULL) {
        int i = 0;
        while (i < BLOCK && data[i] == 0) i++;
        if (i == BLOCK) return true;                                                // It is all 0 already.
        *p = calloc(PIECE,BLOCK);
        if (*p == NULL) return false;
    }
    memcpy(*p + (block % PIECE) * BLOCK,data,BLOCK);
    return true;
}

static uint32_t _Get(const uint8_t *p,int size) {
    uint32_t n = 0;
    while (size-- > 0) n = (n << 8) | p[size];
    return n;
}

static void _Put(uint8_t *p,uint32_t n,int size) { while (size-- > 0) { *p++ = n;n >>= 8; } }

static uint32_t _GetFAT(uint32_t cluster) {
    uint8_t b[BLOCK];
    if (cluster / 128 >= fatSize) return NO_MORE;
    F256FolderRead(firstFAT + cluster / 128,b);
    return _Get(b + (cluster % 128) * 4,4) & 0x0FFFFFFF;
}

static void _SetFAT(uint32_t cluster,uint32_t next) {
    uint8_t b[BLOCK];
    for (int i = 0;i < 2;i++) {
        F256FolderRead(firstFAT + i * fatSize + cluster / 128,b);
        _Put(b + (cluster % 128) * 4,next,4);
        F256FolderWrite(firstFAT + i * fatSize + cluster / 128,b);
    }
}

static uint32_t _ClusterBlock(uint32_t cluster) { return firstData + (cluster - 2) * perCluster; }

/**
 * @brief      Put some data in new clusters, one after another.
 *
 * @return     The first, or 0 if there is no data.
 */
static uint32_t _Store(const uint8_t *data,uint32_t size) {
    const uint32_t bytes = perCluster * BLOCK,count = (size + bytes - 1) / bytes,first = nextCluster;
    for (uint32_t i = 0;i < count;i++) _SetFAT(first + i,(i == count - 1) ? 0x0FFFFFFF : first + i + 1);
    for (uint32_t at = 0;at < size;at += BLOCK) {
        uint8_t b[BLOCK] = { 0 };
        memcpy(b,data + at,(size - at < BLOCK) ? size - at : BLOCK);
        F256FolderWrite(_ClusterBlock(first) + at / BLOCK,b);
    }
    nextCluster += count;
    return (count == 0) ? 0 : first;
}

/**
 * @brief      Read a file or directory of the card's.
 *
 * @param[in]  size  Its size, or 0 for all its clusters
 *
 * @return     It, to be freed, or NULL. size is set if it was 0.
 */
static uint8_t *_Fetch(uint32_t cluster,uint32_t *size) {
    const uint32_t bytes = perCluster * BLOCK;
    uint32_t count = 0;
    for (uint32_t c = cluster;c >= 2 && c < NO_MORE && count < MOST_FILE / bytes;c = _GetFAT(c)) count++;
    if (*size > count * bytes) return NULL;                                         // It isn't finished.
    uint8_t *data = malloc(count * bytes + 1);
    if (data == NULL) return NULL;
    uint32_t c = cluster;
    for (uint32_t i = 0;i < count;i++,c = _GetFAT(c)) {
        for (uint32_t j = 0;j < perCluster;j++) F256FolderRead(_ClusterBlock(c) + j,data + i * bytes + j * BLOCK);
    }
    if (*size == 0) *size = count * bytes;
    return data;
}

static uint32_t _Sum(const uint8_t *data,uint32_t size) {
    uint32_t n = 2166136261u;
    for (uint32_t i = 0;i < size;i++) n = (n ^ data[i]) * 16777619;
    return n;
}

static KNOWN *_Find(const char *path) {
    for (int i = 0;i < knownCount;i++) if (strcasecmp(known[i].path,path) == 0) return &known[i];
    return NULL;
}

static KNOWN *_Remember(const char *path,bool isDirectory,uint32_t size,uint32_t sum) {
    if (knownCount == knownSpace) {
        KNOWN *more = realloc(known,(knownSpace + 256) * sizeof(KNOWN));
        if (more == NULL) return NULL;
        known = more;knownSpace += 256;
    }
    known[knownCount] = (KNOWN){ strdup(path),size,sum,isDirectory,true };
    return &known[knownCount++];
}

// *******************************************************************************************
//
//                                      From the PC, to the card
//
// *******************************************************************************************

/**
 * @brief      Can a name be put in a directory ? (Not those that begin with a dot, or have other letters.)
 */
static bool _IsUsable(const char *name) {
    if (name[0] == '.' || name[0] == '\0' || strlen(name) > 100) return false;
    for (const char *p = name;*p != '\0';p++) if (*p < ' ' || *p > '~' || strchr("\"*/:<>?\\|",*p) != NULL) return false;
    return true;
}

/**
 * @brief      Make an 8.3 name : letters, then ~ and a number that no other in the directory has.
 */
static void _ShortName(const char *name,int number,uint8_t *to) {
    char end[12];
    const char *dot = strrchr(name,'.');
    int n = 0;
    memset(to,' ',11);
    for (const char *p = name;*p != '\0' && p != dot && n < 8;p++) if (isalnum((uint8_t)*p) || *p == '_' || *p == '-') to[n++] = toupper((uint8_t)*p);
    const int size = snprintf(end,sizeof(end),"~%d",number);
    memcpy(to + ((n > 8 - size) ? 8 - size : n),end,size);
    if (dot != NULL) for (int i = 0;i < 3 && dot[i + 1] != '\0';i++) to[8 + i] = isalnum((uint8_t)dot[i + 1]) ? toupper((uint8_t)dot[i + 1]) : '_';
}

/**
 * @brief      Add an entry to a directory being made : its long name, in pieces of 13 letters backwards, then itself.
 */
static uint8_t *_AddEntry(uint8_t *to,const char *name,int number,const FSOBJECTINFO *f,uint32_t cluster) {
    static const uint8_t places[13] = { 1,3,5,7,9,14,16,18,20,22,24,28,30 };
    uint8_t shortName[11],sum = 0;
    _ShortName(name,number,shortName);
    for (int i = 0;i < 11;i++) sum = (sum >> 1) + (sum << 7) + shortName[i];
    const int length = strlen(name),count = (length + 12) / 13;
    for (int i = count - 1;i >= 0;i--,to += 32) {
        to[0] = (i + 1) | ((i == count - 1) ? 0x40 : 0);to[11] = LONG_NAME;to[13] = sum;
        for (int j = 0;j < 13;j++) {
            const int at = i * 13 + j;
            _Put(to + places[j],(at < length) ? name[at] : (at == length) ? 0 : 0xFFFF,2);
        }
    }
    memcpy(to,shortName,11);
    to[11] = f->isDirectory ? DIRECTORY : 0x20;
    _Put(to + 20,cluster >> 16,2);_Put(to + 22,f->time,2);_Put(to + 24,f->date,2);_Put(to + 26,cluster,2);
    if (!f->isDirectory) _Put(to + 28,f->size,4);
    return to + 32;
}

/**
 * @brief      Put a file on the card.
 */
static bool _AddFile(const char *path,FSOBJECTINFO *f,uint32_t *cluster) {
    char full[PATH * 2];
    snprintf(full,sizeof(full),"%s/%s",top,path);
    if (f->size > MOST_FILE || total + f->size > MOST_ALL) { LOG("%s is too big for the card.",path);return false; }
    const int32_t file = FSOpenMode(full,FSMODE_READ);
    if (file < 0) return false;
    uint8_t *data = malloc(f->size + 1);
    const int32_t got = (data == NULL) ? -1 : FSRead(file,data,f->size);
    FSClose(file);
    const bool ok = got == (int32_t)f->size;
    if (ok) { *cluster = _Store(data,f->size);total += f->size;_Remember(path,false,f->size,_Sum(data,f->size)); }
    free(data);
    return ok;
}

/**
 * @brief      Put a directory on the card, and all that is in it.
 *
 * @param[in]  path    From the top one, which is ""
 * @param[in]  parent  The directory it is in, 0 for the top one
 *
 * @return     Its cluster
 */
static uint32_t _AddDirectory(const char *path,uint32_t parent,int deep) {
    char full[PATH * 2];
    FSOBJECTINFO f;
    int count = 0,space = 64;
    FSOBJECTINFO *all = malloc(space * sizeof(FSOBJECTINFO));
    snprintf(full,sizeof(full),path[0] ? "%s/%s" : "%s",top,path);
    const int32_t handle = FSOpenDirectory(full);
    while (handle >= 0 && all != NULL && FSReadDirectory(handle,&f) == 0) {
        if (!_IsUsable(f.name) || (f.isDirectory && deep == MOST_DEEP)) continue;
        if (count == space) {
            FSOBJECTINFO *more = realloc(all,(space *= 2) * sizeof(FSOBJECTINFO));
            if (more == NULL) break;
            all = more;
        }
        all[count++] = f;
    }
    if (handle >= 0) FSCloseDirectory(handle);
    //
    //      Its own clusters are chosen first, as what is in it needs to know where it is.
    //
    const uint32_t bytes = perCluster * BLOCK,most = 64 + (count + 1) * 32 * 10;
    const uint32_t clusters = (most + bytes - 1) / bytes;
    uint8_t *data = calloc(clusters,bytes),*to = data;
    uint32_t first = nextCluster;
    if (data == NULL || all == NULL) { free(data);free(all);return 0; }
    if (parent == 0) {
        first = 2;memcpy(to,"F256 DISK  \x08",12);_Put(to + 24,0x21,2);to += 32;
        for (uint32_t i = 0;i < clusters;i++) _SetFAT(i == 0 ? 2 : nextCluster + i - 1,i == clusters - 1 ? 0x0FFFFFFF : nextCluster + i);
        nextCluster += clusters - 1;
    } else {
        for (uint32_t i = 0;i < clusters;i++) _SetFAT(first + i,i == clusters - 1 ? 0x0FFFFFFF : first + i + 1);
        nextCluster += clusters;
        for (int i = 0;i < 2;i++,to += 32) {
            memcpy(to,i ? "..         \x10" : ".          \x10",12);
            const uint32_t c = i ? (parent == 2 ? 0 : parent) : first;
            _Put(to + 20,c >> 16,2);_Put(to + 26,c,2);_Put(to + 24,0x21,2);
        }
    }
    const uint32_t rest = nextCluster - (clusters - 1);                             // The top one's second and on
    for (int i = 0;i < count;i++) {
        char below[PATH];
        uint32_t cluster = 0;
        if (snprintf(below,sizeof(below),path[0] ? "%s/%s" : "%s%s",path,all[i].name) >= (int)sizeof(below)) continue;
        if (all[i].isDirectory) {
            _Remember(below,true,0,0);
            cluster = _AddDirectory(below,first,deep + 1);
            if (cluster == 0) continue;
        } else if (!_AddFile(below,&all[i],&cluster)) continue;
        to = _AddEntry(to,all[i].name,i + 1,&all[i],cluster);
    }
    for (uint32_t i = 0;i < clusters * perCluster;i++) {
        const uint32_t c = (i < perCluster) ? first : (parent == 0) ? rest + i / perCluster - 1 : first + i / perCluster;
        F256FolderWrite(_ClusterBlock(c) + i % perCluster,data + i * BLOCK);
    }
    free(data);free(all);
    return first;
}

/**
 * @brief      Read a directory, as a card.
 *
 * @param      blocks  How big the card is
 */
bool F256FolderOpen(const char *name,uint32_t *blocks) {
    FSOBJECTINFO f;
    uint8_t b[BLOCK];
    snprintf(top,sizeof(top),"%s",name);
    if (strcmp(name,"/") != 0 && strcmp(name,".") != 0 && (FSStatus(top,&f) != 0 || !f.isDirectory)) return false;
    pieces = calloc(PIECES,sizeof(uint8_t *));
    if (pieces == NULL || !F256Format(F256FolderWrite,MEGABYTES)) { F256FolderClose();return false; }
    F256FolderRead(0,b);partition = _Get(b + 454,4);
    F256FolderRead(partition,b);
    perCluster = b[13];fatSize = _Get(b + 36,4);firstFAT = partition + _Get(b + 14,2);firstData = firstFAT + fatSize * 2;
    nextCluster = 3;total = 0;
    _AddDirectory("",0,0);
    F256FolderRead(partition + 1,b);                                                 // How much is free, and where to look for it
    _Put(b + 488,_Get(b + 488,4) - (nextCluster - 3),4);_Put(b + 492,nextCluster,4);
    F256FolderWrite(partition + 1,b);
    *blocks = MEGABYTES * 2048;
    return true;
}

// *******************************************************************************************
//
//                                      From the card, to the PC
//
// *******************************************************************************************

static void _SyncFile(const char *path,uint32_t cluster,uint32_t size) {
    char full[PATH * 2];
    uint32_t got = size;
    KNOWN *k = _Find(path);
    uint8_t *data = (size == 0) ? malloc(1) : _Fetch(cluster,&got);
    if (k != NULL) k->seen = true;
    if (data == NULL) return;
    const uint32_t sum = _Sum(data,size);
    if (k == NULL || k->isDirectory || k->size != size || k->sum != sum) {
        snprintf(full,sizeof(full),"%s/%s",top,path);
        const int32_t file = FSOpenMode(full,FSMODE_WRITE | FSMODE_CREATE);
        if (file >= 0 && FSWrite(file,data,size) == (int32_t)size) {
            if (k == NULL) _Remember(path,false,size,sum); else { k->size = size;k->sum = sum; }
        } else LOG("Can't write %s",full);
        if (file >= 0) FSClose(file);
    }
    free(data);
}

static void _SyncDirectory(const char *path,uint32_t cluster,int deep) {
    static const uint8_t places[13] = { 1,3,5,7,9,14,16,18,20,22,24,28,30 };
    char name[262] = "",below[PATH],full[PATH * 2];
    uint32_t size = 0;
    uint8_t *data = _Fetch(cluster,&size);
    if (data == NULL) return;
    for (const uint8_t *e = data;e < data + size && e[0] != 0;e += 32) {
        if (e[0] == 0xE5) { name[0] = '\0';continue; }
        if (e[11] == LONG_NAME) {                                                   // The last piece comes first
            if (e[0] & 0x40) memset(name,0,sizeof(name));
            const int at = ((e[0] & 31) - 1) * 13;
            if (at >= 0 && at < 260 - 13) for (int j = 0;j < 13;j++) name[at + j] = (e[places[j]] == 0xFF) ? 0 : e[places[j]];
            continue;
        }
        if (name[0] == '\0' && (e[11] & 8) == 0) {
            int n = 0;
            for (int i = 0;i < 11;i++) { if (i == 8 && e[8] != ' ') name[n++] = '.';if (e[i] != ' ') name[n++] = tolower(e[i]); }
            name[n] = '\0';
        }
        const uint32_t first = _Get(e + 26,2) | (_Get(e + 20,2) << 16);
        if ((e[11] & 8) == 0 && _IsUsable(name) && deep <= MOST_DEEP &&
            snprintf(below,sizeof(below),path[0] ? "%s/%s" : "%s%s",path,name) < (int)sizeof(below)) {
            if (e[11] & DIRECTORY) {
                KNOWN *k = _Find(below);
                if (k == NULL) { snprintf(full,sizeof(full),"%s/%s",top,below);FSCreateDirectory(full);k = _Remember(below,true,0,0); }
                if (k != NULL) k->seen = true;
                _SyncDirectory(below,first,deep + 1);
            } else _SyncFile(below,first,_Get(e + 28,4));
        }
        name[0] = '\0';
    }
    free(data);
}

/**
 * @brief      Write back what has changed.
 */
void F256FolderSync(void) {
    char full[PATH * 2];
    for (int i = 0;i < knownCount;i++) known[i].seen = false;
    _SyncDirectory("",2,0);
    for (int i = knownCount - 1;i >= 0;i--) {                                       // Those that have gone. (What is in a directory is
        if (known[i].seen) continue;                                                // after it, so goes first.)
        snprintf(full,sizeof(full),"%s/%s",top,known[i].path);
        FSRemove(full);
        free(known[i].path);
        memmove(known + i,known + i + 1,(--knownCount - i) * sizeof(KNOWN));
    }
}

void F256FolderClose(void) {
    if (pieces != NULL) for (int i = 0;i < PIECES;i++) free(pieces[i]);
    free(pieces);pieces = NULL;
    for (int i = 0;i < knownCount;i++) free(known[i].path);
    knownCount = 0;
}

#endif
