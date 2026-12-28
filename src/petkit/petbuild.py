"""Compiles a pet. Only changed files are compiled again, several at a time.

Windows: needs `pip install ziglang` (a C compiler in a Python package).  macOS: Xcode's clang.
Linux: gcc or clang, with the GTK 3 headers (libgtk-3-dev)."""
import concurrent.futures as cf
import glob
import hashlib
import os
import shutil
import subprocess
import sys

KIT = "src/petkit"
WIN, MAC = sys.platform == "win32", sys.platform == "darwin"


def compiler():
    if os.environ.get("PET_CC"):
        return os.environ["PET_CC"].split("|")
    if WIN:
        return [sys.executable, "-m", "ziglang", "cc"]
    return ["cc"]


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    return r.returncode, r.stdout + r.stderr


def build(name, main, defines=(), rc=None, embeds=()):
    """name: program; main: its C file; embeds: files the program contains (to know when to rebuild)."""
    out = f"dist/{name}"
    os.makedirs("build", exist_ok=True)
    os.makedirs(out, exist_ok=True)
    cc = compiler()
    flags = ["-Os", "-std=gnu11", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Wno-unknown-pragmas", "-Wno-ignored-pragmas", "-DPLUTOVG_BUILD", "-DPLUTOVG_BUILD_STATIC", "-ffunction-sections", "-fdata-sections",
             f"-I{KIT}", "-Ithird_party/plutovg", *defines]
    libs, plat = [], "pk_linux.c"
    if WIN:
        flags += ["-target", "x86_64-windows-gnu", "-Ithird_party/webview2"]
        libs = ["-target", "x86_64-windows-gnu", "-luser32", "-lgdi32", "-lole32", "-lshell32", "-lshlwapi", "-ladvapi32",
                "-Wl,--subsystem,windows", "-Wl,--gc-sections", "-s"]
        plat = "pk_win.c"
    elif MAC:
        arch = os.environ.get("PET_ARCH", "arm64 x86_64").split()
        flags += ["-mmacosx-version-min=11.0"] + [x for a in arch for x in ("-arch", a)]
        libs = flags[-1 - 2 * len(arch):] + ["-framework", "Cocoa", "-framework", "QuartzCore", "-framework", "WebKit", "-Wl,-dead_strip"]
        plat = "pk_mac.m"
    else:
        flags += subprocess.check_output(["pkg-config", "--cflags", "gtk+-3.0"], text=True).split()
        libs = subprocess.check_output(["pkg-config", "--libs", "gtk+-3.0", "fontconfig"], text=True).split() + \
            ["-lm", "-ldl", "-Wl,--gc-sections", "-s"]
    sources = [main, f"{KIT}/pk_common.c", f"{KIT}/pk_music.c", f"{KIT}/{plat}", *sorted(glob.glob("third_party/plutovg/*.c"))]
    common = b"".join(open(f, "rb").read() for f in sorted(glob.glob(f"{KIT}/*.h") + glob.glob("third_party/plutovg/*.h")))
    extra = b"".join(open(f, "rb").read() for f in embeds)

    def one(src):
        f = list(flags)
        if src.endswith(".m"):
            f += ["-fobjc-arc"]
        if "third_party" in src:
            f += ["-w"]
        if "third_party" in src or src.endswith("pk_common.c"):
            f += ["-O2"]       # the drawing: speed matters more than size
        if src == main:     # compilers with a cache of their own don't notice changes in embedded files
            f = f + ["-DEMBEDS=" + hashlib.sha256(extra).hexdigest()[:16]]
        key = hashlib.sha256(open(src, "rb").read() + common + repr((cc, f)).encode() + (extra if src == main else b"")).hexdigest()[:16]
        obj = f"build/{os.path.splitext(os.path.basename(src))[0]}-{key}.o"
        if os.path.exists(obj):
            return obj, 0, ""
        code, text = run([*cc, *f, "-c", src, "-o", obj])
        return obj, code, text

    with cf.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) // 2)) as pool:
        results = list(pool.map(one, sources))
    for _, code, text in results:
        if text.strip():
            print(text)
    if any(code for _, code, _ in results):
        sys.exit("compiling failed")
    objs = [o for o, _, _ in results]
    if WIN and rc:
        res = f"build/{name}.res"
        code, text = run([*cc[:-1], "rc", rc, res])
        if code:
            sys.exit(text)
        objs.append(res)
    exe = f"{out}/{name}" + (".exe" if WIN else "")
    code, text = run([*cc, *objs, *libs, "-o", exe])
    if code:
        sys.exit(text)
    if WIN:
        shutil.copy("third_party/webview2/WebView2Loader.dll", out)
        for junk in glob.glob(f"{out}/*.pdb") + glob.glob(f"{out}/*.lib"):
            os.remove(junk)
    print(exe, os.path.getsize(exe) // 1024, "KB")
    return exe
