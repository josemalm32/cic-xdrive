from pathlib import Path
import os, sys, tempfile, subprocess
root = Path(__file__).resolve().parent.parent
fw = root.parent/"cic-plugin-framework"/"include"
bd = root/"third_party"/"bmw-diagnostics"
src = root/"src"
tests = root/"tests"
CASES = [
    ("test.c", [src, fw], [], []),
    ("test_scan.c", [src, bd], [bd/"proto.c"], []),
    ("test_event.c", [src, fw, bd], [bd/"proto.c"], ["-pthread"]),
    ("test_service.c", [src, bd], [bd/"proto.c"], []),
    ("test_worker.c", [src, fw, bd], [bd/"proto.c"], ["-pthread"]),
    ("test_e70.c", [src, fw, bd], [bd/"proto.c"], ["-pthread"]),
    ("test_lmv.c", [src, bd], [bd/"proto.c"], []),
]
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/"test.exe"
    for name, incs, extra, flags in CASES:
        cmd = ["gcc", "-Wall", "-Wextra", "-Werror", *[f"-I{i}" for i in incs],
               tests/name, *extra, *flags, "-o", exe]
        subprocess.run(cmd, check=True)
        subprocess.run([exe], cwd=tmp, check=True)
    # The real transport against a simulated car: the commands must reach it.
    driver = Path(tmp)/"wire.exe"
    subprocess.run(["gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", f"-I{src}", f"-I{bd}", tests/"wire_driver.c",
                    bd/"proto.c", bd/"transport_moip.c", bd/"moip.c", "-o", driver, *(["-lws2_32"] if os.name == "nt" else [])], check=True)
    subprocess.run([sys.executable, tests/"test_wire.py", driver], check=True)
    print("all tests passed")
