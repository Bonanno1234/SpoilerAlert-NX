import os
import sys
import json
import shutil
import subprocess

ROOT = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.dirname(ROOT)
BUILD_DIR = os.path.join(ROOT, "build")
RELEASE_DIR = os.path.join(ROOT, "RELEASE")
DKP = r"C:\devkitPro"
TOOLS_BIN = os.path.join(DKP, "tools", "bin")

ELF2NSO = os.path.join(TOOLS_BIN, "elf2nso.exe")
NPDMTOOL = os.path.join(TOOLS_BIN, "npdmtool.exe")
NACPTOOL = os.path.join(TOOLS_BIN, "nacptool.exe")

# Auto-locate hacbrewpack.exe (64-bit v3.05) and prod.keys (can also pass via env vars)
SAK_BIN = os.path.join(ROOT, "tools")
ZS_HBP = os.path.join(ROOT, "tools", "hacbrewpack.exe")
HACBREWPACK = os.environ.get("HACBREWPACK", ZS_HBP if os.path.exists(ZS_HBP) else os.path.join(SAK_BIN, "hacbrewpack.exe"))
PROD_KEYS = os.environ.get("PROD_KEYS", os.path.join(SAK_BIN, "prod.keys"))

TITLE_ID = "01005350414C4000"  # SPAL = Spoiler Alert


def make_sanitized_keys(src_keys, dst_keys):
    """Extract only the 3 keys hacBrewPack v3.05 needs with LF-only line endings."""
    wanted = ("header_key", "key_area_key_application_00", "master_key_00")
    found = {}
    with open(src_keys, "r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = [p.strip() for p in line.split("=", 1)]
            if k in wanted:
                found[k] = v
    missing = [k for k in wanted if k not in found]
    if missing:
        raise RuntimeError(f"Missing required keys in {src_keys}: {missing}")
    with open(dst_keys, "w", encoding="ascii", newline="\n") as f:
        for k in wanted:
            f.write(f"{k} = {found[k]}\n")
    return dst_keys


def make_npdm_json(dst_json, title_name):
    """FW 23.0.0 verified NPDM config (application_type=1, cpu 0..2, prio 28..59)."""
    npdm = {
        "name": title_name,
        "title_id": f"0x{TITLE_ID}",
        "title_id_range_min": f"0x{TITLE_ID}",
        "title_id_range_max": f"0x{TITLE_ID}",
        "program_id": f"0x{TITLE_ID}",
        "program_id_range_min": f"0x{TITLE_ID}",
        "program_id_range_max": f"0x{TITLE_ID}",
        "version": "0x00000000",
        "signature_key_generation": 0,
        "main_thread_stack_size": "0x00100000",
        "main_thread_priority": 44,
        "default_cpu_id": 0,
        "process_category": 0,
        "is_retail": True,
        "pool_partition": 0,
        "is_64_bit": True,
        "address_space_type": 3,
        "optimize_memory_allocation": False,
        "disable_device_address_space_merge": False,
        "enable_alias_region_extra_size": False,
        "prevent_code_reads": False,
        "system_resource_size": "0x01000000",
        "filesystem_access": {
            "permissions": "0xffffffffffffffff"
        },
        "service_access": ["*"],
        "service_host": [],
        "kernel_capabilities": [
            {
                "type": "kernel_flags",
                "value": {
                    "highest_thread_priority": 59,
                    "lowest_thread_priority": 28,
                    "lowest_cpu_id": 0,
                    "highest_cpu_id": 2
                }
            },
            {
                "type": "syscalls",
                "value": {
                    "svcSetHeapSize": "0x01",
                    "svcSetMemoryPermission": "0x02",
                    "svcSetMemoryAttribute": "0x03",
                    "svcMapMemory": "0x04",
                    "svcUnmapMemory": "0x05",
                    "svcQueryMemory": "0x06",
                    "svcExitProcess": "0x07",
                    "svcCreateThread": "0x08",
                    "svcStartThread": "0x09",
                    "svcExitThread": "0x0a",
                    "svcSleepThread": "0x0b",
                    "svcGetThreadPriority": "0x0c",
                    "svcSetThreadPriority": "0x0d",
                    "svcGetThreadCoreMask": "0x0e",
                    "svcSetThreadCoreMask": "0x0f",
                    "svcGetCurrentProcessorNumber": "0x10",
                    "svcSignalEvent": "0x11",
                    "svcClearEvent": "0x12",
                    "svcMapSharedMemory": "0x13",
                    "svcUnmapSharedMemory": "0x14",
                    "svcCreateTransferMemory": "0x15",
                    "svcCloseHandle": "0x16",
                    "svcResetSignal": "0x17",
                    "svcWaitSynchronization": "0x18",
                    "svcCancelSynchronization": "0x19",
                    "svcArbitrateLock": "0x1a",
                    "svcArbitrateUnlock": "0x1b",
                    "svcWaitProcessWideKeyAtomic": "0x1c",
                    "svcSignalProcessWideKey": "0x1d",
                    "svcGetSystemTick": "0x1e",
                    "svcConnectToNamedPort": "0x1f",
                    "svcSendSyncRequest": "0x21",
                    "svcGetProcessId": "0x24",
                    "svcGetThreadId": "0x25",
                    "svcBreak": "0x26",
                    "svcOutputDebugString": "0x27",
                    "svcGetInfo": "0x29",
                    "svcMapPhysicalMemory": "0x2c",
                    "svcUnmapPhysicalMemory": "0x2d",
                    "svcSetThreadActivity": "0x32",
                    "svcGetThreadContext3": "0x33",
                    "svcWaitForAddress": "0x34",
                    "svcSignalToAddress": "0x35"
                }
            },
            {
                "type": "min_kernel_version",
                "value": "0x0091"
            },
            {
                "type": "handle_table_size",
                "value": 512
            },
            {
                "type": "application_type",
                "value": 1
            }
        ]
    }
    with open(dst_json, "w", encoding="utf-8", newline="\n") as f:
        json.dump(npdm, f, indent=2)
    return dst_json


def build_one_nsp(edition: str):
    """Build either 'EN' or 'VI' standalone installable Switch NSP."""
    is_vi = (edition.upper() == "VI")
    tag = "VietHoa" if is_vi else "EN"
    title_str = "Spoiler Alert (Vietnamese Edition)" if is_vi else "Spoiler Alert"
    author_str = "Port & VietHoa by Bonano" if is_vi else "Port by Bonano"
    out_nsp = os.path.join(RELEASE_DIR, f"SpoilerAlert_{tag}_v1.0.nsp")

    elf = os.path.join(BUILD_DIR, "SpoilerAlert.elf")
    icon = os.path.join(ROOT, "assets", "icon.jpg")
    if not os.path.exists(elf):
        raise FileNotFoundError(f"Missing ELF: {elf}. Run build_switch.py first.")
    if not os.path.exists(HACBREWPACK):
        raise FileNotFoundError(f"Missing hacbrewpack.exe at {HACBREWPACK}")
    if not os.path.exists(PROD_KEYS):
        raise FileNotFoundError(f"Missing prod.keys at {PROD_KEYS}")

    stage = os.path.join(BUILD_DIR, f"nsp_stage_{tag}")
    if os.path.exists(stage):
        shutil.rmtree(stage)
    exefs = os.path.join(stage, "exefs")
    romfs_data = os.path.join(stage, "romfs", "data")
    control = os.path.join(stage, "control")
    nsp_out_dir = os.path.join(stage, "out")
    os.makedirs(exefs, exist_ok=True)
    os.makedirs(romfs_data, exist_ok=True)
    os.makedirs(control, exist_ok=True)
    os.makedirs(nsp_out_dir, exist_ok=True)
    os.makedirs(RELEASE_DIR, exist_ok=True)

    # 1. exefs/main + exefs/main.npdm
    subprocess.run([ELF2NSO, elf, os.path.join(exefs, "main")], check=True)
    npdm_json = make_npdm_json(os.path.join(stage, "npdm.json"), "SpoilerAlert")
    subprocess.run([NPDMTOOL, npdm_json, os.path.join(exefs, "main.npdm")], check=True)

    # 2. control/control.nacp + icon
    subprocess.run([NACPTOOL, "--create", title_str, author_str, "1.0.0",
                    os.path.join(control, "control.nacp")], check=True)
    if os.path.exists(icon):
        shutil.copy2(icon, os.path.join(control, "icon_AmericanEnglish.dat"))

    # 3. romfs/data: data.win + *.ogg (+ vi_strings.txt for VI edition ONLY)
    game_files = ["data.win"] + [f for f in os.listdir(GAME_DIR) if f.lower().endswith(".ogg")]
    for fn in game_files:
        src = os.path.join(GAME_DIR, fn)
        if os.path.exists(src):
            shutil.copy2(src, os.path.join(romfs_data, fn))
    if is_vi:
        vi_src = os.path.join(ROOT, "SD_CARD", "switch", "spoiler_alert", "vi_strings.txt")
        if not os.path.exists(vi_src):
            raise FileNotFoundError(f"Missing vi_strings.txt at {vi_src}")
        shutil.copy2(vi_src, os.path.join(romfs_data, "vi_strings.txt"))

    # 4. Sanitized keys + hacBrewPack v3.05
    keys_path = make_sanitized_keys(PROD_KEYS, os.path.join(stage, "hbp_keys.dat"))
    cmd = [
        HACBREWPACK,
        "-k", keys_path,
        "--titleid", TITLE_ID,
        "--exefsdir", exefs,
        "--romfsdir", os.path.join(stage, "romfs"),
        "--controldir", control,
        "--nspdir", nsp_out_dir,
        "--nologo",
    ]
    print(f"[NSP-{tag}] Running hacBrewPack...")
    res = subprocess.run(cmd, cwd=stage, capture_output=True, text=True)
    if res.returncode != 0:
        print(res.stdout)
        print(res.stderr)
        raise RuntimeError(f"hacBrewPack failed for {tag}")

    built = [f for f in os.listdir(nsp_out_dir) if f.lower().endswith(".nsp")]
    if not built:
        raise RuntimeError(f"No .nsp produced in {nsp_out_dir}")
    shutil.move(os.path.join(nsp_out_dir, built[0]), out_nsp)
    print(f"[NSP-{tag}] SUCCESS: {out_nsp} ({os.path.getsize(out_nsp):,} bytes)")
    return out_nsp


def main():
    modes = sys.argv[1:] if len(sys.argv) > 1 else ["EN", "VI"]
    for m in modes:
        build_one_nsp(m)


if __name__ == "__main__":
    main()
