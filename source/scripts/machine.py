#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Foenix F256 in control.py.
#       Date :      31st December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

import os,time
from control import *

NAME = "the Foenix F256"
GREETING = "F256CONTROL"
ROMS = "foenix-f256"
START_DIRECTORY = "/software/foenix-f256"
HAS = "sound network profile regs load type joy mouse screen"
FRAME_RATE = 25175000 / (800 * 525)   # 59.94 frames a second
REGISTERS = ["A","X","Y","S","P","PC","MMU","IO"]
FLAGS = ("P","NV-BDIZC")
MEMORIES = { "all":("MEM","SETMEM","the machine's, with no MMU"),"io":("IO {0}",None,"an I/O page's, from C000") }
JOYSTICK = { "up":1,"down":2,"left":4,"right":8,"fire":16,"fire2":32,"fire3":64 }
JOYSTICK_WORD = "JOY"

#
#       The text on the screen, from its own memory : I/O page 2.
#
def ScreenLines(link):
    control = ReadMemory(link,0xD001,1,"IO 0")[0]
    columns,rows = 40 if control & 2 else 80,(50 if control & 1 else 60) >> ((control >> 2) & 1)
    data = ReadMemory(link,0xC000,columns * rows,"IO 2")
    return [ "".join(chr(c) if 0x20 <= c < 0x7F else "." for c in data[y * columns:y * columns + columns]).rstrip() for y in range(rows) ]

def TypeText(link,text,timeout = 60):
    link.Command("TYPE",Hex(text.replace("\\n","\n").encode("latin-1")))
    end = time.time() + timeout
    while link.Command("TYPE") != "0":
        if time.time() > end: raise ControlError("It is still typing")
        time.sleep(0.05)

@Command("model [k | jr | k2 | jr2]","which it is, and change it. It is reset if it changes",words = (0,1))
def Model(link,storage,words,args):
    models = { "k":"K","jr":"J","k2":"K2","jr2":"J2" }
    if words and words[0].lower() not in models: raise ControlError("It can be k, jr, k2 or jr2")
    reply = link.Command("MODEL",*[ models[w.lower()] for w in words ])
    print("F256" + { "K":"K","J":"Jr","K2":"K2","J2":"Jr2" }[reply])
    if words: link.Command("RESET","1")

@Command("mmu","the MMU's four LUTs")
def MMU(link,storage,words,args):
    used,slots = link.Command("MMU").split()
    for i in range(4): print("{0}{1} : {2}".format(">" if i == int(used) else " ",i," ".join(slots[i * 16 + j * 2:i * 16 + j * 2 + 2] for j in range(8))))

@Command("cart [name | -]","what cartridge is in, or change it, and restart","media",(0,1))
def Cart(link,storage,words,args):
    name = link.Command("CART",*[ "-" if TakenOut(w) else Name(w) for w in words ],timeout = 60)
    if words: link.Command("RESET","1")
    ShowIn("cartridge",Text(name))

@Command("card\ncard <image>\ncard dir <directory>\ncard new <image> <megabytes>\ncard -",
    "what SD card is in\nput an image in, and reset\na directory of the storage as one (the PC only), and reset\nmake an empty one (64 to 2047), and reset\ntake it out, and reset",
    "media",words = (0,3))
def Card(link,storage,words,args):
    if words:
        if TakenOut(words[0]): link.Command("CARD","-")
        elif words[0] == "dir" and len(words) == 2: link.Command("CARD","D",Name(words[1]))
        elif words[0] == "new" and len(words) == 3: link.Command("CARD","N",Name(words[1]),"{0:X}".format(int(words[2])),timeout = 300)
        elif len(words) == 1: link.Command("CARD","C",Name(words[0]))
        else: raise ControlError("card [<image> | dir <directory> | new <image> <megabytes> | -]")
        link.Command("RESET","1")
    kind,name = (link.Command("CARD") + " ").split(" ")[:2]
    print({ "-":"There isn't one","C":"SD card ","D":"Directory " }[kind] + bytes.fromhex(name).decode("utf-8"))

@Command("start <file>","put a program on the storage, reset, and run it : .pgz, .pgx, .kup or .bas","media",(1,1))
def Start(link,storage,words,args):
    if not storage.Exists(START_DIRECTORY): storage.MakeDirectory(START_DIRECTORY)
    name = START_DIRECTORY + "/" + os.path.basename(words[0])
    with open(words[0],"rb") as f: storage.WriteAll(name,f.read())
    link.Command("RESET","1")
    link.Command("LOAD",Name(name))

@Command("image <local> [file]","copy a card image, but not its empty parts (default /software/foenix-f256/card.img)","files",words = (1,2))
def ImageCommand(link,storage,words,args):
    storage.WriteImage(words[1] if len(words) > 1 else START_DIRECTORY + "/card.img",words[0])

@Command("reset [cold]","reset, as the reset button, or as turning it off and on",words = (0,1))
def ResetCommand(link,storage,words,args):
    link.Command("RESET","1" if words else "0")
