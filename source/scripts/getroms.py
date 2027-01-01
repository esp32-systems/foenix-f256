# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Gets the F256's firmware from its makers' release, if it is the right one.
#       Date :      31st December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py [directory]
#
#       The directory is build/roms/foenix-f256 if not given, where the PC's emulator looks as well as in
#       /systems/roms/foenix-f256 on its storage. "control.py roms" sends them from there to the SD card. Nothing is
#       written unless all are right. See documents/roms.md.
#
import hashlib,io,os,sys,urllib.request,zipfile

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/foenix-f256")
SOURCE = "https://github.com/wildbitscomputing/firmware/releases/download/release-2025.13.1/f256_firmware_2025.13.zip"
#
#       Each file, and its SHA-256. SuperBASIC has others for the K2 and Jr2 in gen2. Two are the same, and
#       the others have -gen2 added to their names here.
#
ROMS = {
    "3b.bin":"4c555c5a48aec86dc288cf4e556130c36132b830fe665bf987c7ffbde68cf5f5",
    "3c.bin":"cc2f4038c8dc36ed0831d97e2199ee01193a5e00065d6f46d0ab035c60f1ecf1",
    "3d.bin":"1896f22851d4012ad7b6f896c35aac3bf47ba718176531cbbc778e0a0b8ab2b7",
    "3e.bin":"f4df7cb1f7631f5009b5de90c96f182e0b5e0b6350702a8c3f60629986213c81",
    "3f.bin":"5ee2337a5be2b40b721adf00efaf790288127dff278553a8683c51a5adbc3a7a",
    "gen1/sb01.bin":"9a7f5146c9ace5fca10efa9586c758e94701df9861f69b3548f56d35995c9740",
    "gen1/sb02.bin":"0015960f7d8fd1b45c9a51e9a6fe4b8e9a21054ed7b22257960462fe8a0c1b8a",
    "gen1/sb03.bin":"a3484753db986b16777678c94f8353c5c68e7a90e48052c332acec8933833d7c",
    "gen1/sb04.bin":"72330d01df37aa63cec219045883f98a2c61621afe6cdc858de002eae7be2a67",
    "gen2/sb03.bin":"60b42f48fc1c6277201d7bbf7f89faf039ee4e2568a470a9bd45ec807f9dda2a",
    "gen2/sb04.bin":"00f8a21196c72fc68862772cc1987d8b5ec7e951d85e0d564975c29606fab9a7",
    "xdev.bin":"0af38cdca4726fda99c7aee13f7989927d9236c84e9e88ebbda7f6f14f9e41e2",
    "dos.bin":"2173c36e3d5d9511f5df8ec4030a114bf8b62e28afc89561b5c7881a4882010f",
    "pexec.bin":"07e3d633157bc7e97cc6a3f244ec07161ab84231c8665f857ce6df10c06b988b",
    "fcartld.bin":"9c84b5c98fbe7f10347fb9907364c06d3fae352adc6b3fd93994e078e2314573",
    "help.bin":"788207a9b8b8d661f5b0004f7340fae87e4c7d2c50b886643e41f7baf4899d18",
    "docs_superbasic1.bin":"db3cc15b53023c82a446ebc172e421bc9ea6d22f08780f5d9f21db825bc3e034",
    "docs_superbasic2.bin":"3af0ca02facc7aa980e0e3de300200c323d3b479d020af3d088b30d8abf7a1a7",
    "docs_superbasic3.bin":"926e6f5b441e38189405f0cc04f770caa520db5dd6ac3b1da36e941905f76905",
    "docs_superbasic4.bin":"900f4631656d147d21e41411df96e5c24ea817ef4448f214511cdb8ca00ee5a6",
    "wget.bin":"167eee5c8a8bdb4f4626db097eeb954183ba99b975567d57a7b61d05576bb1d4",
    "fm.00":"8bf0de7bf4f85d850d4a894a0676a624b363baf702cd8d6a9d6475d086c34c5d",
    "fm.01":"a82d736d0341411adf6a059a939050a813719b985e2d041a574160a9478b4cb1",
    "fm.02":"cc3545288da8fb11c84a9b334d07f0d19e66cb3545ad148ee9e00876dc1e99d9",
    "fm.03":"c0f50e438a7204ce34c72adda3cd78c0590cd7a8812194c0a9ec05d9a0b4407f",
    "fm.04":"95846cfb64fb48da0ef10fc9d11e84429d1475b849b9f348f757e4d4fbb1fec7",
    "fm.05":"ae7512bb3b7e2b98464780d7ad812e5d165795e1fa7f942e66604abd59ea9e9b",
    "fm.06":"3c4c4e942bc94701ad3f3dee70eb3342a56871c84c989a500dd077ea260644e8",
    "fm.07":"263058ea6ef2660d70f089a2af820891d86d81a7a4ad2af46e04e7ca49e6f748",
    "mless01.bin":"64b7f9fff3079102efd63a383c4e1809c74f86b58b5d691399af0888d52af296",
    "mless02.bin":"92d928bb0e4e61811486769dbc45ebe39768a1ad21fd27126bb67ddb056ee387",
    "mless03.bin":"e1a94a4495293126ab71bfa9172717ba1e2fed9b1036d374e00e3c85bab6a832",
    "mless04.bin":"99ded103b5bc148e21070cbeb39d2a3de65e2317bb44ea14c42a929ad42c4952"
}

def Get():
    with urllib.request.urlopen(SOURCE,timeout = 60) as f: pack = zipfile.ZipFile(io.BytesIO(f.read()))
    files = {}
    for name in ROMS:                                                               # (The release may have them all in a directory.)
        found = [n for n in pack.namelist() if n == name or n.endswith("/" + name)]
        if len(found) == 1 and pack.getinfo(found[0]).file_size <= 8192: files[name] = pack.read(found[0])
    return files

def Main(target):
    files = Get()
    for name,sha in ROMS.items():
        if hashlib.sha256(files.get(name,b"")).hexdigest() != sha: sys.exit("{0} isn't the right file".format(name))
    os.makedirs(target,exist_ok = True)
    for name in ROMS:
        to = os.path.basename(name).replace(".bin","-gen2.bin") if name.startswith("gen2/") else os.path.basename(name)
        with open(os.path.join(target,to),"wb") as f: f.write(files[name])
    print("{0} files, in {1}".format(len(ROMS),target))

if __name__ == "__main__": Main(sys.argv[1] if len(sys.argv) > 1 else TARGET)
