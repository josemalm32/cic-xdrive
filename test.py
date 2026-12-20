from pathlib import Path
import tempfile, subprocess
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/"test.exe"
    subprocess.run(["gcc","-Wall","-Wextra","-Werror","-I../cic-plugin-framework/include","test.c","-o",exe],check=True)
    subprocess.run([exe],cwd=tmp,check=True)
    subprocess.run(["gcc","-Wall","-Wextra","-Werror","-I../cic-bmw-diagnostics/src","test_scan.c","../cic-bmw-diagnostics/src/proto.c","-o",exe],check=True)
    subprocess.run([exe],cwd=tmp,check=True)
    subprocess.run(["gcc","-Wall","-Wextra","-Werror","-I../cic-plugin-framework/include","-I../cic-bmw-diagnostics/src","test_event.c","../cic-bmw-diagnostics/src/proto.c","-pthread","-o",exe],check=True)
    subprocess.run([exe],cwd=tmp,check=True)
    subprocess.run(["gcc","-Wall","-Wextra","-Werror","-I../cic-bmw-diagnostics/src","test_service.c","../cic-bmw-diagnostics/src/proto.c","-o",exe],check=True)
    subprocess.run([exe],cwd=tmp,check=True)
    subprocess.run(["gcc","-Wall","-Wextra","-Werror","-I../cic-bmw-diagnostics/src","test_lmv.c","../cic-bmw-diagnostics/src/proto.c","-o",exe],check=True)
    subprocess.run([exe],cwd=tmp,check=True)
