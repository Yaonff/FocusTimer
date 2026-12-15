"""Check project C sources against generated ESP-IDF include paths using ESP-Clang.

This checks C syntax/API types; it does not link firmware or exercise hardware.
Run an IDF configure/build first to generate compile_commands.json.
"""
import argparse
import ctypes
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys


def split_command(command):
    if os.name != "nt":
        return shlex.split(command)
    count = ctypes.c_int()
    split = ctypes.windll.shell32.CommandLineToArgvW
    split.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_int)]
    split.restype = ctypes.POINTER(ctypes.c_wchar_p)
    pointer = split(command, ctypes.byref(count))
    if not pointer:
        raise OSError("CommandLineToArgvW failed")
    try:
        return [pointer[index] for index in range(count.value)]
    finally:
        free = ctypes.windll.kernel32.LocalFree
        free.argtypes = [ctypes.c_void_p]
        free(pointer)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=Path("build/ble-clang"))
    parser.add_argument("--config-dir", type=Path)
    parser.add_argument("--picolibc-include", type=Path)
    parser.add_argument("--define", action="append", default=[],
                        help="Additional compiler definition, e.g. TIMER_SCREEN_DOWN_ORIENTATION=ORIENTATION_Z_NEG")
    arguments = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    build = arguments.build_dir.resolve()
    config = arguments.config_dir.resolve() if arguments.config_dir else None
    entries = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    checked = 0
    for entry in entries:
        source = Path(entry["file"]).resolve()
        if source.suffix != ".c" or not source.is_relative_to(root):
            continue
        relative = source.relative_to(root)
        if relative.parts[0] not in ("components", "main"):
            continue
        original = entry.get("arguments") or split_command(entry["command"])
        command = [original[0]]
        skip = False
        for argument in original[1:]:
            if skip:
                skip = False
                continue
            if argument in ("-o", "-MF", "-MT", "-MQ"):
                skip = True
                continue
            if argument in ("-c", "-MD", "-MMD"):
                continue
            if config and argument.startswith("-I"):
                include = argument[2:].replace("\\", "/").lower()
                if include == (build / "config").as_posix().lower():
                    argument = "-I" + config.as_posix()
            command.append(argument)
        if arguments.picolibc_include:
            command.extend(["-isystem", str(arguments.picolibc_include.resolve()),
                            "-D__PICOLIBC_ERRNO_FUNCTION=__errno"])
        command.extend("-D" + value for value in arguments.define)
        command.extend(["-fsyntax-only", "-Wall", "-Wextra", "-Werror"])
        result = subprocess.run(command, cwd=entry["directory"], capture_output=True)
        if result.returncode:
            print(f"FAIL: {relative.as_posix()}", flush=True)
            sys.stdout.flush()
            sys.stdout.buffer.write(result.stdout + result.stderr)
            return result.returncode
        print(f"PASS: {relative.as_posix()}", flush=True)
        checked += 1
    if checked == 0:
        raise SystemExit("No project C sources found in compile_commands.json")
    print(f"{checked} ESP32-S3 source checks passed; no firmware link/hardware test implied.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
