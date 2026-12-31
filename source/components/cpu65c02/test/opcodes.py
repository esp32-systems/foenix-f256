# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      opcodes.py
#       Purpose :   Tests a CPU core with the first few of the SingleStepTests project's tests of each opcode.
#       Date :      31st December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 -I opcodes.py <65c02 or 65816> <directory> <program>
#
#       Each file has 10,000 tests, in several megabytes : only the start of each is fetched, once, into the
#       directory. The program is given a line for each test : its name, then the registers, memory and
#       cycles before and after. Registers are PC S P A X Y, and for a 65816 DBR D PBR E.
#
import concurrent.futures,json,os,re,subprocess,sys,urllib.error,urllib.request

URL = { "65c02":"https://raw.githubusercontent.com/SingleStepTests/65x02/main/wdc65c02/v1/{0}.json",
        "65816":"https://raw.githubusercontent.com/SingleStepTests/65816/main/v1/{0}.json" }
SIZE = 160000                                                                   # Bytes of each file : 200 tests or more
REGISTERS = ("pc","s","p","a","x","y","dbr","d","pbr","e")

def Get(job):
    url,path = job
    if os.path.exists(path): return
    request = urllib.request.Request(url,headers = { "Range":"bytes=0-{0}".format(SIZE - 1),"User-Agent":"Mozilla/5.0" })
    try:
        with urllib.request.urlopen(request,timeout = 60) as f: data = f.read(SIZE)
    except urllib.error.HTTPError as e:
        if e.code != 416: raise
        data = b""                                                              # The file is empty : it has no tests.
    with open(path + ".part","wb") as f: f.write(data)
    os.rename(path + ".part",path)

def State(s):
    ram = s["ram"]
    return [ s.get(r,0) for r in REGISTERS ] + [ len(ram) ] + [ n for pair in ram for n in pair ]

def Tests(path):                                                                # The last one is cut short.
    with open(path,encoding = "utf-8") as f: text = f.read()
    for part in re.findall(r'\{\s*"name".*?"cycles":\s*\[.*?\]\s*\]\s*\}',text,re.S):
        t = json.loads(part)
        yield [ t["name"].replace(" ","_"),len(t["cycles"]) ] + State(t["initial"]) + State(t["final"])

def Main(cpu,directory,program):
    os.makedirs(directory,exist_ok = True)
    names = [ "{0:02x}".format(i) for i in range(256) ]
    if cpu == "65816": names = [ n + mode for n in names for mode in (".n",".e") ]
    paths = [ os.path.join(directory,n + ".json") for n in names ]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        list(pool.map(Get,[ (URL[cpu].format(n),p) for n,p in zip(names,paths) ]))
    p = subprocess.Popen([ program ],stdin = subprocess.PIPE,text = True)
    for path in paths:
        for t in Tests(path): p.stdin.write(" ".join(str(n) for n in t) + "\n")
    p.stdin.close()
    sys.exit(p.wait())

Main(*sys.argv[1:4])
