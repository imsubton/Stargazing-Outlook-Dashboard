import os
import shutil
import subprocess

Import("env")


def _find_extra_image(env, filename):
    for item in env.get("FLASH_EXTRA_IMAGES", []):
        if len(item) >= 2:
            path = env.subst(str(item[1]))
            if os.path.basename(path).lower() == filename.lower() and os.path.isfile(path):
                return path
    return None


def _resolve_esptool_cmd(env):
    uploader = env.subst("$UPLOADER")
    python_exe = env.subst("$PYTHONEXE")

    if uploader and os.path.isfile(uploader):
        if uploader.lower().endswith(".py"):
            return [python_exe, uploader]
        return [uploader]

    platform = env.PioPlatform()
    esptool_dir = platform.get_package_dir("tool-esptoolpy")
    if esptool_dir:
        for candidate in ("esptool.py", "esptool.exe", "esptool"):
            full = os.path.join(esptool_dir, candidate)
            if os.path.isfile(full):
                if full.lower().endswith(".py"):
                    return [python_exe, full]
                return [full]

    return [python_exe, "-m", "esptool"]


def _resolve_flash_freq(env):
    board = env.BoardConfig()
    f_flash = str(board.get("build.f_flash", "40000000L")).upper().rstrip("L")
    try:
        mhz = int(f_flash) // 1000000
        if mhz in (20, 26, 40, 80):
            return f"{mhz}m"
    except ValueError:
        pass
    return "40m"


def merge_firmware(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    project_dir = env.subst("$PROJECT_DIR")
    platform = env.PioPlatform()

    firmware_bin = str(target[0])
    bootloader_bin = os.path.join(build_dir, "bootloader.bin")
    partitions_bin = os.path.join(build_dir, "partitions.bin")

    boot_app0_bin = _find_extra_image(env, "boot_app0.bin")
    if not boot_app0_bin:
        framework_dir = platform.get_package_dir("framework-arduinoespressif32")
        if framework_dir:
            candidate = os.path.join(framework_dir, "tools", "partitions", "boot_app0.bin")
            if os.path.isfile(candidate):
                boot_app0_bin = candidate

    required = [
        ("0x1000", bootloader_bin),
        ("0x8000", partitions_bin),
        ("0xe000", boot_app0_bin),
        ("0x10000", firmware_bin),
    ]

    for offset, path in required:
        if not path or not os.path.isfile(path):
            print(f"[merge_firmware] ERROR: Missing binary for offset {offset}: {path}")
            env.Exit(1)

    output_dir = os.path.join(project_dir, "web-flasher")
    os.makedirs(output_dir, exist_ok=True)
    output_bin = os.path.join(output_dir, "stargazer-cyd.bin")

    board = env.BoardConfig()
    flash_mode = board.get("build.flash_mode", "dio")
    flash_freq = _resolve_flash_freq(env)
    flash_size = board.get("upload.flash_size", "4MB")

    cmd = _resolve_esptool_cmd(env) + [
        "--chip",
        "esp32",
        "merge_bin",
        "-o",
        output_bin,
        "--flash_mode",
        flash_mode,
        "--flash_freq",
        flash_freq,
        "--flash_size",
        flash_size,
        "0x1000",
        bootloader_bin,
        "0x8000",
        partitions_bin,
        "0xe000",
        boot_app0_bin,
        "0x10000",
        firmware_bin,
    ]

    print(f"[merge_firmware] Merging images into {output_bin} ...")
    result = subprocess.run(cmd, check=False)
    if result.returncode != 0:
        print(f"[merge_firmware] ERROR: esptool merge_bin failed with code {result.returncode}")
        env.Exit(result.returncode)

    size_kb = os.path.getsize(output_bin) / 1024.0
    print(f"[merge_firmware] Created {output_bin} ({size_kb:.1f} KB)")

    docs_dir = os.path.join(project_dir, "docs")
    if os.path.isdir(docs_dir):
        docs_bin = os.path.join(docs_dir, "stargazer-cyd.bin")
        shutil.copy2(output_bin, docs_bin)
        print(f"[merge_firmware] Synced {docs_bin} ({size_kb:.1f} KB)")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_firmware)
