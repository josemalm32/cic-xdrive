import os, subprocess, zipfile
from pathlib import Path
root=Path(__file__).resolve().parent
os.chdir(root)
import sys
sys.path.insert(0,str(Path("../cic-plugin-framework/tools").resolve()))
from build import Tool
tool=Tool()
Path("out").mkdir(exist_ok=True)
so=root/"out/xdrive.so"
cc=["-m4","-ml"]
bd=root/"third_party/bmw-diagnostics"
fw=root.parent/"cic-plugin-framework"/"include"
objs=[]
for src in [root/"src/module.c",bd/"proto.c",bd/"transport_moip.c",bd/"moip.c"]:
    obj=so.parent/(src.stem+".o")
    tool.run("ntosh-gcc-3.3.5",[*cc,"-D_QNX_SOURCE","-std=gnu99","-Wall","-Werror","-Os","-fPIC",f"-I{root/'src'}",f"-I{fw}",f"-I{bd}","-c",src,"-o",obj])
    objs.append(obj)
tool.run("ntosh-gcc-3.3.5",[*cc,*objs,"-shared","-Wl,-z,defs","-lsocket","-o",so])
data=so.read_bytes()
assert data[:6]==b"\x7fELF\x01\x01" and data[16:20]==bytes([3,0,42,0])
with zipfile.ZipFile("out/xdrive-diagnosis-0.8.2.zip","w") as z:
    z.write(so,"cic-xdrive/xdrive.so")
    z.write("plugin.ini","cic-xdrive/plugin.ini")
    z.write("LICENSE.md","cic-xdrive/LICENSE.md")
    z.write("NOTICE.md","cic-xdrive/NOTICE.md")
# python build.py <CFW-x.y.z-usb.zip>: also writes one USB package with CFW and xDrive.
if len(sys.argv)>1:
    cfw=Path(sys.argv[1])
    out=Path("out")/cfw.name.replace("-usb.zip","-xDrive-0.8.2-usb.zip")
    with zipfile.ZipFile(cfw) as a, zipfile.ZipFile("out/xdrive-diagnosis-0.8.2.zip") as b, zipfile.ZipFile(out,"w") as z:
        for src,prefix in ((a,""),(b,"plugins/")):
            for i in src.infolist():
                info=zipfile.ZipInfo(prefix+i.filename,i.date_time)
                info.compress_type=zipfile.ZIP_DEFLATED
                info.external_attr=i.external_attr
                z.writestr(info,src.read(i))
