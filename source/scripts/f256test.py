#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      f256test.py
#       Purpose :   Runs the automatic tests of the PC's emulator, and says which pass.
#       Date :      31st December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 f256test.py [part of a name] ...
#
#       Needs build/f256, and 64tass. Those that say so need the firmware too (getroms.py). Each has a storage
#       directory of its own, in build/tests. See documents/development/tests.md.
#
import array,os,random,shutil,socket,subprocess,sys,time,wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE,"../.."))
PROGRAM = os.path.join(ROOT,"build","f256")
WORK = os.path.join(ROOT,"build","tests")
SOURCES = os.path.join(ROOT,"source","tests")
CPU_TESTS = os.path.join(ROOT,"build","dormann-7954e2dbb49c469ea286070bf46cdd71aeb29e4b","bin_files")
RAM,TEXT,COLOURS = 0x10000,0x90000,0x92000                                      # In a -dump
FRAME_RATE = 25175000 / (800 * 525)
RESULTS = 0x7E00                                                                # What check.inc has

class Failed(Exception): pass

TESTS = []
def Test(description):
    def Add(function): TESTS.append((function.__name__,description,function))
    return Add

#
#       Running it. The storage is build/tests/<test>, which starts empty.
#
class Machine:
    def __init__(self,name):
        self.storage = os.path.join(WORK,name)
        shutil.rmtree(self.storage,ignore_errors = True)
        os.makedirs(self.storage)

    def Path(self,name): return os.path.join(self.storage,name)

    def Put(self,name,data):
        os.makedirs(os.path.dirname(self.Path(name)),exist_ok = True)
        with open(self.Path(name),"wb") as f: f.write(data)
        return self.Path(name)

    def Assemble(self,source,name = "test.prg",options = ("--cbm-prg",)):
        r = subprocess.run([ "64tass","-q",*options,"-o",self.Path(name),os.path.join(SOURCES,source) ],capture_output = True,text = True)
        if r.returncode != 0: raise Failed(r.stdout + r.stderr)
        return self.Path(name)

    def Run(self,*options,frames = 600,speed = 0):                              # What it said, and its memory
        dump,picture = self.Path("dump.bin"),self.Path("picture.ppm")
        r = subprocess.run([ PROGRAM,"-storage",self.storage,"-headless","-speed",str(speed),"-frames",str(frames),
                             "-dump",dump,"-screenshot",picture,*options ],capture_output = True,text = True,timeout = 300)
        if r.returncode != 0: raise Failed("it ended with {0} : {1}".format(r.returncode,(r.stdout + r.stderr)[-500:]))
        with open(dump,"rb") as f: self.memory = f.read()
        if len(self.memory) > 0x94000: self.memory = self.memory[:TEXT] + self.memory[-0x4000:] # (A K2 or Jr2 has 2MB.)
        with open(picture,"rb") as f: self.picture = f.read()[-1280 * 720 * 3:]
        return r.stdout + r.stderr

    def Lines(self,rows = range(60)):                                           # The text on the screen
        text = self.memory[TEXT:TEXT + 4800]
        return [ "".join(chr(c) if 32 <= c < 127 else "." for c in text[y * 80:y * 80 + 80]).rstrip() for y in rows ]

    def Has(self,*lines):                                                       # Each is a whole line of it, in this order
        shown = self.Lines()
        at = 0
        for line in lines:
            while at < len(shown) and shown[at] != line: at += 1
            if at == len(shown): raise Failed("there is no '{0}' in\n{1}".format(line,"\n".join(s for s in shown if s)))
            at += 1

    def Pixel(self,x,y):                                                        # Of 640 x 480 : $RRGGBB. Even ones are exact.
        at = ((y * 3 // 2) * 1280 + 160 + x * 3 // 2) * 3
        return int.from_bytes(self.picture[at:at + 3],"big")

    def Checks(self,output):                                                    # What check.inc's programs leave
        if "Stopped" not in output: raise Failed("it didn't finish")
        done,wrong = self.memory[RESULTS],self.memory[RESULTS + 1]
        if done == 0 or wrong != 0:
            r = self.memory[RESULTS + 2:]
            raise Failed("{0} of {1} wrong : ".format(wrong,done) + ", ".join("{0} is ${1:02X}, not ${2:02X}".format(*r[i * 3:i * 3 + 3])
                                                                               for i in range(min(wrong,30))))
        return "{0} checks".format(done)

# *******************************************************************************************
#
#                                          The processor
#
# *******************************************************************************************

def Dormann(m,name,success,*options):                                           # A STP where it gets to if it is right
    path = os.path.join(CPU_TESTS,name)
    if not os.path.exists(path): return "skipped"
    with open(path,"rb") as f: image = bytearray(f.read())
    image[success] = 0xDB
    out = m.Run("-testat","400","-test",m.Put("test.prg",bytes(2) + image),*options,frames = 1200)
    if "Stopped at ${0:04X}".format(success + 1) not in out: raise Failed(out.strip().split("\n")[-2])
    return "all of it"

@Test("Klaus Dormann's 6502 test, in the F256's memory")
def dormann6502(m): return Dormann(m,"6502_functional_test.bin",0x3469)

@Test("His test of what a 65C02 adds")
def dormann65c02(m): return Dormann(m,"65C02_extended_opcodes_test.bin",0x24F1)

@Test("The 6502 test, with a 65C816")
def dormann65816(m): return Dormann(m,"6502_functional_test.bin",0x3469,"-c816")

# *******************************************************************************************
#
#                                          The machine
#
# *******************************************************************************************

@Test("The MMU and the I/O pages")
def memory(m): return m.Checks(m.Run("-test",m.Assemble("machine/memory.asm")))

@Test("The same, with a 65C816")
def memory816(m): return m.Checks(m.Run("-c816","-test",m.Assemble("machine/memory.asm")))

@Test("256K of RAM in the expansion socket")
def expansion(m): return m.Checks(m.Run("-expansion","-test",m.Assemble("machine/expansion.asm")))

def Second(m,model,number,dots,*options):
    return m.Checks(m.Run("-model",model,*options,"-test",
                          m.Assemble("machine/second.asm",options = ("--cbm-prg","-D","ID=" + str(number),"-D","DOTS=" + str(dots)))))

@Test("The K2's 2MB, second flash, and clock")
def second(m): return Second(m,"k2",0x91,2)

@Test("The same in a Jr2, with a 65C816")
def secondjr(m): return Second(m,"jr2",0xA2,2,"-c816")

@Test("The same in a K2 whose CPU has the usual clock")
def secondslow(m): return Second(m,"k2",0x11,4,"-core","1")

@Test("Arithmetic, DMA, timers, interrupts, the clock, random numbers")
def system(m): return m.Checks(m.Run("-test",m.Assemble("machine/system.asm")))

# *******************************************************************************************
#
#       The picture : random ones, compared with a slow and simple model of TinyVicky. This is written from
#       the manual, a pixel at a time, and shares nothing with the C.
#
# *******************************************************************************************

class Scene:
    lines = 480

    def __init__(self,seed):
        r = self.random = random.Random(seed)
        self.ram = bytearray(0x10000)                                           # Up to $5000 is the program's
        for at in range(0x5000,0x10000):
            if r.random() < 0.6: self.ram[at] = r.randrange(256)
        self.io = { (page,0xC000):bytearray(4800) for page in (2,3) }
        for matrix in self.io.values(): matrix[:] = r.randbytes(4800)
        self.fonts = r.randbytes(0x1000)
        self.luts = r.randbytes(0x1000)
        self.text = r.randbytes(0x80)
        self.gamma = r.randbytes(0x300)
        self.control = bytearray(24)
        self.bitmaps,self.maps,self.sets,self.sprites = bytearray(24),bytearray(36),bytearray(32),bytearray(512)
        self.Choose()
        self.pointer = bytes(r.choice((0,r.randrange(256))) for i in range(256))
        self.pointed,self.place = r.randrange(2),(r.randrange(60,560) & ~1,r.randrange(40,350) & ~1)

    def Address(self,step = 1): return self.random.randrange(0x5000,0xF000,step).to_bytes(3,"little")

    def Choose(self):
        r = self.random
        self.control[0] = r.choice((0x01,0x3C,0x3C,0x3F,0x7C,0x2C,0x34,0x3F))
        self.control[1] = r.randrange(64) & 0x36                                # (Not 70Hz : that is tested by itself)
        self.control[2] = r.choice((0,1,2,4,5,6)) | (r.choice((0,1,2,4,5,6)) << 4)
        self.control[3] = r.choice((0,1,2,4,5,6))
        if r.random() < 0.4: self.control[4:10] = bytes([ 1 ]) + r.randbytes(3) + bytes([ r.randrange(16) * 2,r.randrange(16) * 2 ])
        self.control[13:16] = r.randbytes(3)
        if r.random() < 0.5: self.control[0x10:0x18] = bytes([ 9,0,r.randrange(256),0,r.randrange(40),0,r.randrange(30),0 ])
        for i in range(3):
            self.bitmaps[i * 8:i * 8 + 4] = bytes([ 1 | (r.randrange(4) << 1) ]) + self.Address()
            self.maps[i * 12:i * 12 + 12] = (bytes([ r.choice((0x01,0x11)) ]) + self.Address(2) + bytes([ r.randrange(1,64),0,r.randrange(1,64),0 ])
                                             + r.randrange(1024).to_bytes(2,"little") + r.randrange(1024).to_bytes(2,"little"))
        for i in range(8): self.sets[i * 4:i * 4 + 4] = self.Address() + bytes([ r.choice((0,8)) ])
        for i in range(64):
            if r.random() < 0.5: continue
            self.sprites[i * 8:i * 8 + 8] = (bytes([ 1 | (r.randrange(64) << 1) ]) + self.Address() + r.randrange(360).to_bytes(2,"little")
                                             + r.randrange(280).to_bytes(2,"little"))

    def Program(self,scene):
        entries = [ (0,0xD100,self.bitmaps),(0,0xD200,self.maps),(0,0xD280,self.sets),(0,0xD900,self.sprites),(0,0xD800,self.text),
                    (1,0xC000,self.fonts),(1,0xD000,self.luts) ]
        entries += [ (0,0xC000 + i * 0x400,self.gamma[i * 256:i * 256 + 256]) for i in range(3) ]
        entries += [ (page,at,data) for (page,at),data in self.io.items() ]
        entries += [ (0,0xCC00,self.pointer),(0,0xD6E0,bytes([ self.pointed,0 ]) + self.place[0].to_bytes(2,"little") + self.place[1].to_bytes(2,"little")) ]
        entries += [ (0,0xD000,self.control) ]
        listed = b"".join(bytes([ page ]) + at.to_bytes(2,"little") + len(data).to_bytes(2,"little") + data for page,at,data in entries)
        ram = bytearray(self.ram)
        ram[0x1000:0x1000 + len(scene) + len(listed) + 1] = scene + listed + b"\xFF"
        self.ram = ram + bytes(0x70000)                                         # What the graphics are made from
        assert 0x1000 + len(scene) + len(listed) < 0x6000
        return bytes(2) + ram

    #
    #       Colours are $RRGGBB, and None is clear.
    #
    def Colour(self,lut,n):
        at = lut * 1024 + n * 4
        return None if n == 0 else int.from_bytes(self.luts[at:at + 3],"little")

    def Read(self,registers,at): return int.from_bytes(registers[at:at + 3],"little")

    def Bitmap(self,i,x,y):
        r = self.bitmaps[i * 8:]
        return self.Colour((r[0] >> 1) & 3,self.ram[self.Read(r,1) + y * 320 + x])

    def Tile(self,i,x,y):
        r = self.maps[i * 12:]
        size = 8 if r[0] & 0x10 else 16
        scrolls = [ r[at] | (r[at + 1] << 8) for at in (8,10) ]
        fine = [ (s & 15) >> 1 if size == 8 else s & 15 for s in scrolls ]
        x += (scrolls[0] >> 4) * size + fine[0]
        y += (scrolls[1] >> 4) * size + fine[1]
        at = self.Read(r,1) + (y // size * r[4] + x // size + 1) * 2       # (One on : see hardware.md.)
        tile,attributes = self.ram[at],self.ram[at + 1]
        s = self.sets[(attributes & 7) * 4:]
        x,y = x % size,y % size
        if s[3] & 8: at = ((tile >> 4) * size + y) * 16 * size + (tile & 15) * size + x
        else: at = (tile * size + y) * size + x
        return self.Colour((attributes >> 3) & 3,self.ram[self.Read(s,0) + at])

    def Sprite(self,x,y):                                                       # The first there, and its layer
        for i in range(64):
            r = self.sprites[i * 8:i * 8 + 8]
            size = (32,24,16,8)[(r[0] >> 5) & 3]
            sx,sy = x + 32 - (r[4] | (r[5] << 8)),y + 32 - (r[6] | (r[7] << 8))
            if not r[0] & 1 or not 0 <= sx < size or not 0 <= sy < size: continue
            colour = self.Colour((r[0] >> 1) & 3,self.ram[self.Read(r,1) + sy * size + sx])
            if colour is not None: return colour,(r[0] >> 3) & 3
        return None,None

    def Graphics(self,x,y):
        on = self.control[0]
        sprite,where = self.Sprite(x,y) if on & 0x20 else (None,None)
        for layer in range(4):
            if where == layer: return sprite
            if layer == 3: break
            which = (self.control[2] & 7,(self.control[2] >> 4) & 7,self.control[3] & 7)[layer]
            colour = None
            if which < 4 and on & 0x08: colour = self.Bitmap(which,x,y)
            if which >= 4 and on & 0x10: colour = self.Tile(which - 4,x,y)
            if colour is not None: return colour
        return self.Read(self.control,13)

    def Character(self,x,y):                                                    # Its colour, and if that is the background, its number
        double = self.control[1]
        x >>= (double >> 1) & 1;y >>= (double >> 2) & 1
        columns = 40 if double & 2 else 80
        column,row = x >> 3,y >> 3
        at = row * columns + column
        c,colours = self.io[2,0xC000][at],self.io[3,0xC000][at]
        cursor = self.control[0x10:]
        if cursor[0] & 1 and (column,row) == (cursor[4],cursor[6]): c = cursor[2]
        on = self.fonts[(0x800 if double & 0x20 else 0) + c * 8 + (y & 7)] & (0x80 >> (x & 7))
        n = (colours >> 4) * 4 if on else 0x40 + (colours & 15) * 4
        return int.from_bytes(self.text[n:n + 3],"little"),None if on else colours & 15

    def Pixel(self,x,y):
        on,more = self.control[0],self.control[1]
        width,height = (self.control[8],self.control[9]) if self.control[4] & 1 else (0,0)
        if x < width or x >= 640 - width or y < height or y >= self.lines - height: colour = self.Read(self.control,5)
        elif not on & 1: colour = self.Graphics(x >> 1,y >> 1)
        else:
            colour,background = self.Character(x - width,y - height)
            if on & 6 == 6 and background is not None and (background == 0 or not more & 0x10): colour = self.Graphics(x >> 1,y >> 1)
        across,down = x - self.place[0],y - self.place[1]
        if self.pointed and 0 <= across < 16 and 0 <= down < 16 and self.pointer[down * 16 + across]: colour = self.pointer[down * 16 + across] * 0x10101
        if on & 0x40: colour = sum(self.gamma[i * 256 + ((colour >> (i * 8)) & 255)] << (i * 8) for i in range(3))
        return colour

@Test("Random pictures, against a model of TinyVicky")
def pictures(m):
    with open(m.Assemble("machine/scene.asm","scene.bin",("--nostart",)),"rb") as f: program = f.read()
    count = 0
    for seed in range(24):
        scene = Scene(seed)
        m.Run("-testat","1000","-test",m.Put("test.prg",scene.Program(program)),frames = 30)
        for y in range(0,480,6):
            for x in range(y % 14 // 2 * 2,640,14):
                wanted,shown = scene.Pixel(x,y),m.Pixel(x,y)
                if wanted != shown:
                    raise Failed("picture {0} (control {1}) at {2},{3} is {4:06X}, not {5:06X}".format(seed,scene.control[:4].hex(),x,y,shown,wanted))
                count += 1
        for y in range(scene.place[1],scene.place[1] + 16,2):                   # The pointer is small, so all of it
            for x in range(scene.place[0],scene.place[0] + 16,2):
                wanted,shown = scene.Pixel(x,y),m.Pixel(x,y)
                if wanted != shown: raise Failed("picture {0}'s pointer at {1},{2} is {3:06X}, not {4:06X}".format(seed,x,y,shown,wanted))
                count += 1
    return "{0} pixels of 24 pictures".format(count)

@Test("The same at 70Hz, which has 400 lines")
def pictures70(m):
    with open(m.Assemble("machine/scene.asm","scene.bin",("--nostart",)),"rb") as f: program = f.read()
    for seed in range(100,106):
        scene = Scene(seed)
        scene.control[1] |= 1
        scene.lines = 400
        m.Run("-testat","1000","-test",m.Put("test.prg",scene.Program(program)),frames = 30)
        for y in range(0,400,6):
            for x in range(y % 14 // 2 * 2,640,14):
                wanted,shown = scene.Pixel(x,y),m.Pixel(x,y + 40)               # It is 600 lines in the middle of 720.
                if wanted != shown: raise Failed("picture {0} at {1},{2} is {3:06X}, not {4:06X}".format(seed,x,y,shown,wanted))
        if any(m.picture[:1280 * 60 * 3]): raise Failed("there is something above it")

# *******************************************************************************************
#
#       Sound : each chip plays a note on its own, which is recorded, and its pitch counted.
#
# *******************************************************************************************

def Poke(m,entries,*options,**more):                                            # Runs scene.asm with a list of them
    with open(m.Assemble("machine/scene.asm","scene.bin",("--nostart",)),"rb") as f: program = f.read()
    listed = b"".join(bytes([ page ]) + at.to_bytes(2,"little") + len(data).to_bytes(2,"little") + bytes(data) for page,at,data in entries)
    return m.Run("-test",m.Put("test.prg",b"\0\x10" + program + listed + b"\xFF"),*options,**more)

def Record(m,entries,*options):                                                 # The pitch and size of left and right
    path = m.Path("sound.wav")
    Poke(m,entries,"-wav",path,*options,frames = 180)
    with wave.open(path) as f:
        rate,count = f.getframerate(),f.getnframes()
        samples = array.array("h",f.readframes(count))
    if abs(count / rate - 180 / FRAME_RATE) > 0.05: raise Failed("{0:.2f} seconds were recorded".format(count / rate))
    result = []
    for channel in (0,1):
        wave_ = samples[channel::2][rate // 2:rate // 2 + rate * 2]             # Two seconds of it
        size = max(wave_) - min(wave_)
        middle,level,crossings = (max(wave_) + min(wave_)) / 2,size / 8,0
        high = wave_[0] > middle
        for v in wave_:                                                         # (Past the middle by enough that noise isn't counted)
            if high and v < middle - level: high = False
            elif not high and v > middle + level: high = True;crossings += 1
        result.append((crossings / 2 if size > 50 else 0,size))
    return result

def Pitches(got,*wanted):
    for (pitch,size),right in zip(got,wanted):
        if abs(pitch - right) > max(1,right * 0.004): raise Failed("{0} is not {1}".format(got,wanted))
    return " ".join("{0:.1f}Hz".format(p) for p,size in got)

def PSGWrites(at,tone): return [ (0,at,[ b ]) for b in (0x80 | (tone & 15),tone >> 4,0x90) ]
def SIDWrites(at,number): return [ (0,at + 0x18,[ 15 ]),(0,at + 5,[ 0,0xF0 ]),(0,at,[ number & 255,number >> 8 ]),(0,at + 4,[ 0x11 ]) ]

@Test("The PSGs, one on each side")
def psg(m): return Pitches(Record(m,[ (0,0xD6A1,[ 4 ]) ] + PSGWrites(0xD600,254) + PSGWrites(0xD610,127)),3579545 / 32 / 254,3579545 / 32 / 127)

@Test("The left PSG, when they are mixed")
def psgmono(m): return Pitches(Record(m,PSGWrites(0xD600,254)),3579545 / 32 / 254,3579545 / 32 / 254)

@Test("The SIDs, one on each side")
def sid(m): return Pitches(Record(m,[ (0,0xD6A1,[ 8 ]) ] + SIDWrites(0xD400,7218) + SIDWrites(0xD500,14436)),440,880)

def OPLWrites():
    writes = [ (0,0xD582,[ 5 ]),(0,0xD581,[ 1 ]) ]
    for r,v in ((0x20,1),(0x23,0x21),(0x40,0x3F),(0x43,0),(0x60,0xF0),(0x63,0xF0),(0x80,0),(0x83,0),(0xC0,0x31),(0xA0,580 & 255),(0xB0,0x30 | (580 >> 8))):
        writes += [ (0,0xD580,[ r ]),(0,0xD581,[ v ]) ]
    return writes

@Test("The OPL3, on both")
def opl3(m): return Pitches(Record(m,OPLWrites()),440,440)

@Test("An F256Jr has no OPL3")
def opl3jr(m): return Pitches(Record(m,OPLWrites(),"-model","jr"),0,0)

@Test("A K2's OPL3, whose pitch isn't from the CPU's clock")
def opl3k2(m): return Pitches(Record(m,OPLWrites(),"-model","k2"),440,440)

@Test("Nor is its SIDs'")
def sidk2(m): return Pitches(Record(m,[ (0,0xD6A1,[ 8 ]) ] + SIDWrites(0xD400,7218) + SIDWrites(0xD500,14436),"-model","k2"),440,880)

# *******************************************************************************************
#
#                                       With the firmware
#
# *******************************************************************************************

@Test("The kernel, and typing in SuperBASIC")
def basic(m):
    m.Run("-type","print 6*7\\n10 for i=1 to 3:print i,i*i:next\\nrun\\n",frames = 900)
    m.Has("print 6*7","42","10 for i=1 to 3:print i,i*i:next","run","1       1","2       4","3       9")

def Typed(m,*options):                                                          # Each kind of key, on each model
    line = 'print 6*7;" Ab(c)~{}|`@#$%^&*_+-=[]\\;:,.<>/?!"'
    m.Run(*options,"-type",line + "\\n",frames = 1500)
    m.Has(line,"42" + line[line.index('"') + 1:-1])

@Test("Every sort of key, on the F256K's keyboard")
def keys(m): Typed(m)

@Test("The same on an F256Jr, with its PS/2 keyboard")
def keysjr(m): Typed(m,"-model","jr")

@Test("The same on a K2, whose keyboard is read for it")
def keysk2(m): Typed(m,"-model","k2")

@Test("The same on a Jr2")
def keysjr2(m): Typed(m,"-model","jr2")

@Test("The kernel and SuperBASIC, with a 65C816")
def basic816(m): Typed(m,"-c816")

FILES = 'save "one.bas"\\nnew\\nload "one.bas"\\nlist\\ndir\\n'

@Test("Saving, loading and a directory, on a new card image")
def card(m):
    m.Run("-newsd","/card.img","64","-type","10 print 5\\n" + FILES,frames = 2500)
    m.Has('save "one.bas"',"Complete.",'load "one.bas"',"Complete.","10    print 5"," one.bas          1 block(s).")
    m.Run("-sd","/card.img","-type",'load "one.bas"\\nrun\\n',frames = 1500)
    m.Has("run","5")

@Test("The same with a directory of the PC's, and what is left in it")
def directory(m):
    m.Put("files/two.bas",b'10 print "from the PC"\r')
    m.Run("-sd","/files","-type",'load "two.bas"\\nrun\\n' + FILES,frames = 3500)
    m.Has("from the PC",'save "one.bas"',"Complete.",'load "one.bas"',"Complete.",'10    print "from the PC"')
    with open(m.Path("files/one.bas"),"rb") as f: text = f.read()
    if text.split() != b'10 print "from the PC"'.split(): raise Failed("one.bas has {0}".format(text))

def Hello(origin):                                                              # Writes HI in the middle of the screen, and stops
    code = bytes.fromhex("78 a9 02 85 01 a9 48 8d 00 cc a9 49 8d 01 cc db".replace(" ",""))
    return origin.to_bytes(3,"little") + len(code).to_bytes(3,"little") + code

@Test("Starting each sort of program file")
def programs(m):
    h = Hello(0x2000)
    code = h[6:]
    kup = bytes([ 0xF2,0x56,1,1,0x40,0x20,0,0,0,0 ]) + b"hello\0\0\0"
    files = { "a.pgz":b"Z" + h + (0x2000).to_bytes(3,"little") + bytes(3),
              "b.pgx":b"PGX\x03" + (0x2000).to_bytes(4,"big") + code,
              "c.kup":(kup + bytes(0x40 - len(kup)) + code).ljust(0x2000,b"\0") }
    for name,data in files.items():
        m.Run("-load",m.Put(name,data),frames = 400)
        if m.memory[TEXT + 0xC00:TEXT + 0xC02] != b"HI": raise Failed(name + " didn't run")
    m.Run("-load",m.Put("d.bas",b'10 for i=1 to 3\n20 print "line";i\n30 next\n'),frames = 900)
    m.Has("line1","line2","line3")
    return "4 kinds"

@Test("A cartridge, started by its name")
def cartridge(m):
    code = Hello(0x2000)[6:]
    kup = bytes([ 0xF2,0x56,1,1,0x40,0x20,0,0,0,0 ]) + b"hello\0\0\0"
    m.Put("hello.kup",(kup + bytes(0x40 - len(kup)) + code).ljust(0x2000,b"\0"))
    m.Run("-cart","/hello.kup","-type","/hello\\n",frames = 900)
    if m.memory[TEXT + 0xC00:TEXT + 0xC02] != b"HI": raise Failed("it didn't run")

#
#       These need the control link, to move things while it runs.
#
class Link:
    def __init__(self,m,*options):
        with socket.socket() as s: s.bind(("localhost",0));port = s.getsockname()[1]
        self.process = subprocess.Popen([ PROGRAM,"-storage",m.storage,"-headless","-control",str(port),*options ],
                                        stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
        for i in range(100):
            try: self.socket = socket.create_connection(("localhost",port),5);break
            except OSError: time.sleep(0.05)
        self.file = self.socket.makefile("rwb");self.socket.settimeout(20)
        self.Command("HELLO")
        self.Command("SPEED","4")

    def __enter__(self): return self
    def __exit__(self,*what): self.socket.close();self.process.kill();self.process.wait()

    def Command(self,*words):
        self.file.write((" ".join(str(w) for w in words) + "\n").encode());self.file.flush()
        reply = self.file.readline().decode().strip()
        if not reply.startswith("OK"): raise Failed("{0} : {1}".format(words[0],reply))
        return reply[3:]

    def Type(self,text):
        self.Command("TYPE",text.encode().hex())
        end = time.time() + 30
        while self.Command("TYPE") != "0":
            if time.time() > end: raise Failed("it won't take keys")
            time.sleep(0.05)
        time.sleep(0.3)

    def Lines(self): 
        text = bytes.fromhex(self.Command("IO","2","C000","1000") + self.Command("IO","2","D000","2C0"))
        return [ text[y * 80:y * 80 + 80].decode("latin-1").rstrip() for y in range(60) ]

@Test("The mouse, from SuperBASIC")
def mouse(m):
    with Link(m) as link:
        link.Type("10 repeat:mdelta x,y,z,a,b,c:until x<>0\\n20 print x;\",\";y;\",\";z\\n".replace("\\n","\n"))
        link.Type("30 repeat:mouse x,y,z,a,b,c:until a<>0\nrun\n")
        time.sleep(0.5)
        link.Command("MOUSE","A","6")                                           # 10 right, 6 down : the kernel halves them
        time.sleep(0.5);link.Command("MOUSE","0","0","1");time.sleep(0.5)
        link.Type("print a\n")
        lines = link.Lines()
        if "5,3,0" not in lines or "-1" not in lines: raise Failed("/".join(l for l in lines[13:] if l))

@Test("The keyboard's matrix, read by a program from either side")
def matrix(m):
    with Link(m,"-test",m.Assemble("machine/matrix.asm")) as link:
        #       The key, its row (from bit 7 of port A) and its column. The last is on the first 6522.
        for code,row,column in (0x1A,6,1),(0x04,6,2),(0x16,6,5),(0x07,5,2),(0x2C,0,4),(0x52,7,7),(0x4F,6,8),(0x51,0,8):
            link.Command("KEYS","0",format(code,"02X"));time.sleep(0.2)
            rows = bytearray(b"\xFF" * 9);columns = bytearray(b"\xFF" * 16)
            rows[column] = 0xFF ^ (0x80 >> row)
            if column < 8: columns[row] = 0xFF ^ (1 << column)
            else: columns[8 + row] = 0x7F
            got = bytes.fromhex(link.Command("PEEK","0200","19").split()[-1])
            if got != rows + columns: raise Failed("key {0:02X} is {1}, not {2}".format(code,got.hex(" "),(rows + columns).hex(" ")))

@Test("The joysticks, from SuperBASIC")
def joystick(m):
    with Link(m) as link:
        link.Command("JOY","0","14");link.Command("JOY","1","A")                # Left and fire, and right and down
        link.Type('print joyx(1);",";joyy(1);",";joyb(1);",";peek($dc00);",";peek($dc01)\n')
        link.Command("JOY","0","0")
        link.Type('print joyx(1);",";peek($dc01)\n')
        lines = link.Lines()
        for line in ("-1,0,-1,235,245","0,245"):
            if line not in lines: raise Failed("/".join(l for l in lines[13:] if l))

@Test("SNES pads, on their adapter")
def pads(m):
    with Link(m) as link:
        link.Command("PAD","0","8010");link.Command("PAD","3","0180")           # B and R, and right and A
        link.Type('poke $d880,5:poke $d880,$85:print peek($d884);",";peek($d885)\n')
        link.Type('print peek($d886);",";peek($d88a);",";peek($d88b)\n')
        lines = link.Lines()
        if "127,14" not in lines or "255,254,7" not in lines: raise Failed("/".join(l for l in lines[13:] if l))

def Main(words):
    if not os.path.exists(PROGRAM): sys.exit("Build it first : make -C source/f256 emulator")
    failed = skipped = 0
    for name,description,function in TESTS:
        if words and not any(w in name for w in words): continue
        start = time.time()
        try:
            result = function(Machine(name)) or "passed"
            if result == "skipped": skipped += 1
        except Failed as e:
            result = "FAILED : {0}".format(e);failed += 1
        print("{0:14} {1:64} {2} ({3:.1f}s)".format(name,description,result,time.time() - start),flush = True)
    print("{0} failed, {1} skipped".format(failed,skipped) if failed or skipped else "All passed")
    sys.exit(failed != 0)

if __name__ == "__main__": Main(sys.argv[1:])
