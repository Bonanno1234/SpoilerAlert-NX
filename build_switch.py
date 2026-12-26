import os
import sys
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor

os.environ["DEVKITPRO"] = "C:/devkitPro"
ROOT = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.dirname(ROOT)
BUILD_DIR = os.path.join(ROOT, "build")
DIST_DIR = os.path.join(ROOT, "SD_CARD", "switch", "spoiler_alert")
DKP = r"C:\devkitPro"

CXX = os.path.join(DKP, "devkitA64", "bin", "aarch64-none-elf-g++.exe")
NACPTOOL = os.path.join(DKP, "tools", "bin", "nacptool.exe")
ELF2NRO = os.path.join(DKP, "tools", "bin", "elf2nro.exe")

SOURCES = [
    "src/main.cpp",
    "src/wad.cpp",
    "src/vfs.cpp",
    "src/audio.cpp",
    "src/input.cpp",
    "src/renderer.cpp",
    "src/vm.cpp",
    "src/engine.cpp",
    "src/gml_builtins.cpp",
]

ARCH_FLAGS = ["-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft", "-fPIE"]
INCLUDES = [
    f"-I{os.path.join(DKP, 'libnx', 'include')}",
    f"-I{os.path.join(DKP, 'portlibs', 'switch', 'include')}",
    f"-I{os.path.join(ROOT, 'src')}",
    f"-I{os.path.join(ROOT, 'third_party')}",
]
CXXFLAGS = [
    "-O2", "-std=c++17", "-ffunction-sections", "-fdata-sections",
    "-D__SWITCH__", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-missing-field-initializers",
] + ARCH_FLAGS + INCLUDES

LIBS = ["-lEGL", "-lGLESv2", "-lglapi", "-ldrm_nouveau", "-lnx", "-lm"]

def prepare_win_specs():
    orig = os.path.join(DKP, "libnx", "switch.specs")
    dst = os.path.join(BUILD_DIR, "switch_win.specs")
    with open(orig, "r", encoding="utf-8") as f:
        txt = f.read()
    txt = txt.replace("/opt/devkitpro", "C:/devkitPro")
    with open(dst, "w", encoding="utf-8") as f:
        f.write(txt)
    return dst

def make_icon():
    icon_out = os.path.join(ROOT, "assets", "icon.jpg")
    os.makedirs(os.path.dirname(icon_out), exist_ok=True)
    if os.path.exists(icon_out):
        return icon_out
    src_art = os.path.join(GAME_DIR, "Bonus Content", "Final Box Art (High-Res).png")
    if os.path.exists(src_art):
        try:
            from PIL import Image
            img = Image.open(src_art).convert("RGB")
            w, h = img.size
            side = min(w, h)
            left = (w - side) // 2
            top = (h - side) // 2
            img = img.crop((left, top, left + side, top + side)).resize((256, 256), Image.Resampling.LANCZOS)
            img.save(icon_out, "JPEG", quality=92)
            print("Generated 256x256 icon:", icon_out)
            return icon_out
        except Exception as e:
            print("Pillow icon generation skipped:", e)
    return None

def copy_game_assets():
    files = ["data.win"] + [f for f in os.listdir(GAME_DIR) if f.lower().endswith(".ogg")]
    for fname in files:
        src = os.path.join(GAME_DIR, fname)
        dst = os.path.join(DIST_DIR, fname)
        if os.path.exists(src) and (not os.path.exists(dst) or os.path.getsize(src) != os.path.getsize(dst)):
            shutil.copy2(src, dst)
    print(f"Synced {len(files)} game data/audio files to {DIST_DIR}")

def compile_one(src_rel):
    src = os.path.join(ROOT, src_rel)
    obj = os.path.join(BUILD_DIR, os.path.basename(src_rel) + ".o")
    cmd = [CXX] + CXXFLAGS + ["-c", src, "-o", obj]
    print(f"[CXX] {src_rel}")
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        print(f"ERROR compiling {src_rel}:\n{res.stdout}\n{res.stderr}")
        return None
    if res.stderr.strip():
        print(f"[WARN {src_rel}]\n{res.stderr.strip()}")
    return obj

def main():
    os.makedirs(BUILD_DIR, exist_ok=True)
    os.makedirs(DIST_DIR, exist_ok=True)
    os.makedirs(os.path.join(DIST_DIR, "save"), exist_ok=True)

    win_specs = prepare_win_specs()
    ldflags = [
        f"-specs={win_specs}",
        "-g", "-Wl,-Map," + os.path.join(BUILD_DIR, "SpoilerAlert.map"),
        f"-L{os.path.join(DKP, 'libnx', 'lib')}",
        f"-L{os.path.join(DKP, 'portlibs', 'switch', 'lib')}",
    ] + ARCH_FLAGS

    with ThreadPoolExecutor(max_workers=6) as ex:
        objs = list(ex.map(compile_one, SOURCES))
    if any(o is None for o in objs):
        sys.exit(1)

    elf = os.path.join(BUILD_DIR, "SpoilerAlert.elf")
    print("[LINK] SpoilerAlert.elf")
    link_cmd = [CXX] + ldflags + objs + LIBS + ["-o", elf]
    res = subprocess.run(link_cmd, capture_output=True, text=True)
    if res.returncode != 0:
        print("LINK ERROR:\n" + res.stdout + "\n" + res.stderr)
        sys.exit(1)

    nacp = os.path.join(BUILD_DIR, "SpoilerAlert.nacp")
    print("[NACP] SpoilerAlert.nacp")
    subprocess.run([NACPTOOL, "--create", "Spoiler Alert", "Port by Bonano", "1.0.0", nacp], check=True)

    icon = make_icon()
    nro = os.path.join(DIST_DIR, "SpoilerAlert.nro")
    print("[NRO] SpoilerAlert.nro")
    nro_cmd = [ELF2NRO, elf, nro, f"--nacp={nacp}"]
    if icon and os.path.exists(icon):
        nro_cmd.append(f"--icon={icon}")
    subprocess.run(nro_cmd, check=True)

    copy_game_assets()
    print(f"\nBUILD SUCCESS! NRO size: {os.path.getsize(nro):,} bytes")
    print(f"Output: {nro}")

if __name__ == "__main__":
    main()
