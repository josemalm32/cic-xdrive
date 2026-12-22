import os, subprocess, zipfile
from pathlib import Path
os.chdir(Path(__file__).resolve().parent)
import sys
sys.path.insert(0,str(Path("../cic-plugin-framework/tools").resolve()))
from build import Tool
tool=Tool()
Path("out").mkdir(exist_ok=True)
so=Path("out/xdrive.so")
cc=["-m4","-ml"]
bd=Path("../cic-bmw-diagnostics")
objs=[]
for src in [Path("src/module.c"),bd/"src/proto.c",bd/"src/transport_moip.c",bd/"third_party/cfw-diag/moip.c"]:
    obj=so.parent/(src.stem+".o")
    tool.run("ntosh-gcc-3.3.5",[*cc,"-D_QNX_SOURCE","-std=gnu99","-Wall","-Werror","-Os","-fPIC","-Isrc","-I../cic-plugin-framework/include","-I../cic-bmw-diagnostics/src","-I../cic-bmw-diagnostics/third_party/cfw-diag","-c",src,"-o",obj])
    objs.append(obj)
tool.run("ntosh-gcc-3.3.5",[*cc,*objs,"-shared","-Wl,-z,defs","-lsocket","-o",so])
data=so.read_bytes()
assert data[:6]==b"\x7fELF\x01\x01" and data[16:20]==bytes([3,0,42,0])
with zipfile.ZipFile("out/xdrive-diagnosis-0.8.1.zip","w") as z:
    z.write(so,"cic-xdrive/xdrive.so")
    z.write("plugin.ini","cic-xdrive/plugin.ini")
    z.write("LICENSE.md","cic-xdrive/LICENSE.md")
    z.write("NOTICE.md","cic-xdrive/NOTICE.md")
