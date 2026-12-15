#!/usr/bin/env python3
"""Build PillOS without make/CMake.

Finds arm-none-eabi-gcc on PATH or in the usual Windows install
locations (GNU Arm Embedded Toolchain from arm.com / winget), compiles
everything in firmware/, and writes build/PillOS.{elf,bin,hex}.

Usage:
    python tools/build.py [--clean]
Exit code is non-zero on any compile/link failure.
"""
import argparse
import glob
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIRMWARE = os.path.join(ROOT, "firmware")
BUILD = os.path.join(ROOT, "build")
TARGET = "PillOS"


def find_toolchain():
    """Return prefix (e.g. 'arm-none-eabi-') for the cross tools."""
    if shutil.which("arm-none-eabi-gcc"):
        return ""
    patterns = [
        r"C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\*\bin",
        r"C:\Program Files\Arm GNU Toolchain arm-none-eabi\*\bin",
        r"C:\ST\STM32CubeIDE*\plugins\com.st.stm32cube.ide.mcu.externaltools.*\tools\bin",
        r"C:\Program Files\STMicroelectronics\STM32CubeIDE*\plugins\com.st.stm32cube.ide.mcu.externaltools.*\tools\bin",
        os.path.expanduser(r"~\AppData\Local\Programs\Arm GNU Toolchain*\bin"),
    ]
    for pat in patterns:
        for bin_dir in sorted(glob.glob(pat), reverse=True):
            if os.path.exists(os.path.join(bin_dir, "arm-none-eabi-gcc.exe")) or \
               os.path.exists(os.path.join(bin_dir, "arm-none-eabi-gcc")):
                print(f"[build] toolchain in {bin_dir}")
                return os.path.join(bin_dir, "arm-none-eabi-")
    return None


def run(cmd):
    print("[build] " + " ".join(cmd))
    result = subprocess.run(cmd)
    if result.returncode != 0:
        sys.exit(result.returncode)


def main():
    parser = argparse.ArgumentParser(description="Build PillOS firmware")
    parser.add_argument("--clean", action="store_true", help="remove build/ first")
    parser.add_argument("--werror", action="store_true", help="treat warnings as errors")
    args = parser.parse_args()

    if args.clean and os.path.isdir(BUILD):
        shutil.rmtree(BUILD)
    os.makedirs(BUILD, exist_ok=True)

    prefix = find_toolchain()
    if prefix is None:
        print("error: arm-none-eabi-gcc not found.\n"
              "Install the GNU Arm Embedded Toolchain (https://developer.arm.com) "
              "or add its bin/ folder to PATH.\n"
              "Windows shortcut:  winget install Arm.GnuArmEmbeddedToolchain",
              file=sys.stderr)
        sys.exit(1)

    cc = prefix + "gcc"
    objcopy = prefix + "objcopy"
    size = prefix + "size"

    cflags = [
        cc,
        "-mcpu=cortex-m4", "-mthumb", "-mabi=aapcs", "-mfloat-abi=soft",
        "-std=c11", "-O2", "-g3", "-Wall", "-Wextra",
        "-ffunction-sections", "-fdata-sections",
        "-I", FIRMWARE,
    ]
    if args.werror:
        cflags.append("-Werror")

    sources = sorted(glob.glob(os.path.join(FIRMWARE, "*.c")))
    objects = []
    for src in sources:
        obj = os.path.join(BUILD, os.path.splitext(os.path.basename(src))[0] + ".o")
        objects.append(obj)
        run(cflags + ["-c", src, "-o", obj])

    elf = os.path.join(BUILD, TARGET + ".elf")
    linker = os.path.join(FIRMWARE, "nrf52840.ld")
    run([cc] + objects + [
        "-mcpu=cortex-m4", "-mthumb", "-mabi=aapcs", "-mfloat-abi=soft",
        "-T", linker,
        "-specs=nano.specs",
        "-Wl,--gc-sections",
        "-Wl,--no-warn-rwx-segments",
        "-Wl,--print-memory-usage",
        "-Wl,-Map," + os.path.join(BUILD, TARGET + ".map"),
        "-lc", "-lm",
        "-o", elf,
    ])

    run([objcopy, "-O", "binary", elf, os.path.join(BUILD, TARGET + ".bin")])
    run([objcopy, "-O", "ihex", elf, os.path.join(BUILD, TARGET + ".hex")])
    print()
    run([size, elf])
    print(f"\n[build] done: {elf}")


if __name__ == "__main__":
    main()
