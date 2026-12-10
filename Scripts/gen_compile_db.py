#!/usr/bin/env python3
"""Generate cmake-build-debug/compile_commands.json for the standards checks.

The engine builds with MSVC, but the member-layout and docs-coverage checkers drive
clang's AST dump, which needs a clang-based compile database. This script emits one
entry per source file with the include directories and defines the Dev configuration
compiles with, written against the clang++ the Visual Studio installation ships.

It is Windows-only: on POSIX, CMake itself writes the canonical database that the
checkers read, and running this script there would overwrite it with VS-clang flags.
The walk enumerates .cpp and .cc only - the three .mm files inherit their flags
through the commonpath fallback of the layout checker instead of their own entries.
"""
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def find_clangpp():
    candidates = [
        r"C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\Llvm\bin\clang++.exe",
        r"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Tools\Llvm\bin\clang++.exe",
    ]
    for candidate in candidates:
        if os.path.isfile(candidate):
            return candidate

    try:
        out = subprocess.run(["where", "clang++"], capture_output=True, text=True)
        for line in out.stdout.splitlines():
            if line.strip() and os.path.isfile(line.strip()):
                return line.strip()
    except OSError:
        pass

    return "clang++"


def source_files():
    for directory in ("Engine", "Applications", "Examples"):
        base = os.path.join(ROOT, directory)
        for dirpath, _, filenames in os.walk(base):
            for name in filenames:
                if name.endswith((".cpp", ".cc")):
                    yield os.path.join(dirpath, name)


def main():
    if os.name != "nt":
        raise SystemExit("gen_compile_db.py is Windows-only; on POSIX, CMake writes the "
                         "canonical compile_commands.json that the checkers read")

    clang = find_clangpp()
    includes = [ROOT, os.path.join(ROOT, "include"), os.path.join(ROOT, "External"),
                os.path.join(ROOT, "Engine"), os.path.join(ROOT, "Engine", "Renderer")]
    defines = ["DEV_BUILD=1", "TEST_ENABLED", "WIN32", "NOMINMAX"]

    clang = clang.replace('\\', '/')
    entries = []
    for source in sorted(source_files()):
        source = source.replace('\\', '/')
        flags = ['"%s"' % clang, '-std=c++23', '-m64', '-w']
        flags += ['-D' + define for define in defines]
        flags += ['-I"%s"' % include.replace('\\', '/') for include in includes]
        flags += ['-c', source]
        entries.append({
            "directory": ROOT.replace('\\', '/'),
            "command": ' '.join(flags),
            "file": source,
        })

    target = os.path.join(ROOT, "cmake-build-debug", "compile_commands.json")
    os.makedirs(os.path.dirname(target), exist_ok=True)
    with open(target, "w", encoding="utf-8", newline="\n") as handle:
        json.dump(entries, handle, indent=1)

    print("wrote %d entries to %s (clang: %s)" % (len(entries), target, clang))
    return 0


if __name__ == "__main__":
    sys.exit(main())
