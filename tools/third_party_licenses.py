#!/usr/bin/env python3
"""Writes installer/THIRD-PARTY-LICENSES.txt: the licenses of the other people's code inside the games.

    python tools/third_party_licenses.py --sdk <rexglue-sdk checkout> [--submodules <folder>] [--check]

Every setup and every Linux tarball of a game carries that file (just/game.just copies it, the maintainer's
`release.py check` refuses a package without it). Run this after a submodule of the SDK moved or a library was added;
--check only says whether the file is still what this script would write (exit code 1 when not). --submodules is the
thirdparty folder of another SDK checkout, for one whose submodules aren't there.

Only what ends up in the shipped files is listed: the SDK's code generator (CLI11, inja, the disassembler), its tests
and the parts the games switch off (Tracy, MoltenVK) stay on the build machine. The texts come from the SDK's own
checkout; installer/licenses/ holds the few that have no file there.
"""
import argparse
import pathlib
import subprocess
import sys

LIB = pathlib.Path(__file__).resolve().parent.parent
OUT = LIB / "installer" / "THIRD-PARTY-LICENSES.txt"
LINE = "=" * 100

INTRO = """\
THIRD-PARTY LICENSES

This game port is built from the work of many people. This file names the code and artwork by others that is inside
its program files, with the license each part comes with. The port's own license is in the file LICENSE.txt
(Linux: LICENSE) next to this one. Nothing here covers the game itself, which you own and supply yourself.
"""

SDK_NOTE = """\
In: rexruntime.dll, rexgpu-xenos.dll, rexgpu-native.dll (Linux: librexruntime.so, librexgpu-*.so) and the game's exe.
Source: https://github.com/tsapZ/rexglue-sdk (a fork of https://github.com/rexglue/rexglue-sdk)

ReXGlue is by Tom Clay and its contributors, on the foundations of the Xenia emulator by Ben Vanik and the Xenia
project contributors. The native Vulkan renderer (rexgpu-native, "New Vulkan" in the settings) is by mitch030504
(https://github.com/tsapZ/rexglue-sdk/pull/4), with later work by tsapZ."""

LGPL_NOTE = """\
In: rexruntime.dll (Linux: librexruntime.so).
Source: FFmpeg     {ffmpeg}
        libmspack  {mspack}

FFmpeg (its libavcodec and libavutil, only the decoder for the Xbox 360's sound) is by the FFmpeg developers, under
the GNU Lesser General Public License, version 2.1 or later. libmspack (only its LZX decompressor) is
(C) 2003-2019 Stuart Caie, under the GNU Lesser General Public License, version 2.1. The library they are in is a
file of its own next to the game's program, and everything needed to build it again, also with a changed FFmpeg or
libmspack, is in the SDK's repository above."""

ART_NOTE = """\
In: the game's exe.

- The menus' stone frame and button bar, by morpheus284 (https://github.com/morpheus284)
- The PlayStation button prompts, by Laytonator2 (https://github.com/Laytonator2)

Both under Creative Commons Attribution 4.0 International, https://creativecommons.org/licenses/by/4.0/
What was changed: https://github.com/tsapZ/skylanders-portal/blob/feature/portal-menu/assets/README.md"""

ZLIB = """\
This software is provided 'as-is', without any express or implied warranty. In no event will the author be held
liable for any damages arising from the use of this software.

Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter
it and redistribute it freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software.
   If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is
   not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original
   software.
3. This notice may not be removed or altered from any source distribution."""


def read(path):
    return path.read_text(encoding="utf-8-sig", errors="strict")  # (universal newlines: CRLF arrives as one)


def text(path):
    data = "\n".join(line.rstrip() for line in read(path).split("\n")).strip("\n")
    if not data.strip():
        raise SystemExit(f"{path} is empty")
    return data


def opening_comment(path):
    """The comment a source file starts with (a /* */ block or // lines), without the comment marks."""
    out = []
    lines = read(path).lstrip("\n").split("\n")
    if lines[0].startswith("//"):
        for line in lines:
            if not line.startswith("//"):
                break
            out.append(line.lstrip("/"))
    else:
        for line in lines:
            out.append(line.split("*/")[0].lstrip().lstrip("/").lstrip("*"))
            if "*/" in line:
                break
    data = "\n".join(line.strip().rstrip("*").rstrip() for line in out).strip("\n")
    if len(data) < 60:
        raise SystemExit(f"{path} doesn't start with its notice any more")
    return data


def submodule_link(sdk, name):
    """The exact source of a submodule: its address at the commit the SDK pins."""
    def git(*args):
        return subprocess.run(["git", "-C", str(sdk), *args], capture_output=True, text=True, check=True).stdout
    url = git("config", "-f", ".gitmodules", f"submodule.thirdparty/{name}.url").strip()
    return f"{url.removesuffix('.git')}/tree/{git('ls-tree', 'HEAD', f'thirdparty/{name}').split()[2]}"


def stb(path):
    """The license at the end of stb_image.h."""
    data = read(path)
    start = data.index("This software is available under 2 licenses")
    return data[start:data.index("*/", start)].replace("-" * 78 + "\n", "").strip()


def sections(sdk, third):
    own = LIB / "installer" / "licenses"
    runtime = "In: rexruntime.dll (Linux: librexruntime.so)."
    gpu = "In: rexgpu-xenos.dll, rexgpu-native.dll (Linux: librexgpu-*.so)."
    both = "In: rexruntime.dll, rexgpu-xenos.dll, rexgpu-native.dll (Linux: librexruntime.so, librexgpu-*.so)."
    game = "In: the game's exe."
    yield "ReXGlue SDK, Xenia and the native Vulkan renderer (BSD 3-Clause)", SDK_NOTE, text(sdk / "LICENSE")
    yield ("gow2-recomp (BSD 3-Clause)",
           "In: rexgpu-xenos.dll, rexgpu-native.dll (Linux: librexgpu-*.so). Parts of the GPU code are adapted from it.\n"
           "Source: https://github.com/santiquiroz/gears-of-war-2-pc-port",
           text(sdk / "docs" / "third_party" / "gow2-recomp-LICENSE.txt"))
    yield ("skylanders-portal (MIT)",
           game + " The portal, its menus and the settings.\nSource: https://github.com/tsapZ/skylanders-portal "
           "(a fork of https://github.com/TheBiemGamer/skylanders-portal)", text(LIB / "LICENSE"))
    yield "Artwork by morpheus284 and Laytonator2 (CC BY 4.0)", ART_NOTE, ""
    yield ("FFmpeg and libmspack (GNU LGPL 2.1)",
           LGPL_NOTE.format(ffmpeg=submodule_link(sdk, "FFmpeg"), mspack=submodule_link(sdk, "libmspack")),
           text(third / "FFmpeg" / "COPYING.LGPLv2.1"))
    yield ("AMD FidelityFX SDK (MIT)",
           "In: amd_fidelityfx_dx12.dll (Linux: libamd_fidelityfx_vk.so, where the build has it).\n"
           "Source: https://github.com/rexglue/FidelityFX-SDK", text(own / "fidelityfx.txt"))
    yield "SDL 3 (zlib)", runtime, text(third / "sdl3" / "LICENSE.txt")
    yield ("HIDAPI (BSD-style, one of the licenses it offers)", game,
           text(LIB / "thirdparty" / "hidapi" / "LICENSE-bsd.txt"))
    yield "Dear ImGui (MIT)", runtime, text(third / "imgui" / "LICENSE.txt")
    yield "fmt (MIT)", both, text(third / "fmt" / "LICENSE")
    yield "spdlog (MIT)", both, text(third / "spdlog" / "LICENSE")
    yield "toml++ (MIT)", both, text(third / "tomlplusplus" / "LICENSE")
    yield "SIMDe (MIT)", "In: the game's exe and the libraries next to it.", text(third / "simde" / "COPYING")
    yield "xxHash (BSD 2-Clause)", both, text(third / "xxHash" / "LICENSE")
    yield "UTF8-CPP (Boost Software License)", runtime, text(third / "utfcpp" / "LICENSE")
    yield "disruptorplus (MIT)", runtime, text(own / "disruptorplus.txt")
    yield "o1heap (MIT)", runtime, text(third / "o1heap" / "LICENSE")
    yield "aes-128 (MIT)", runtime, text(third / "aes_128" / "LICENSE")
    yield "DES (MIT)", runtime, text(third / "crypto" / "des" / "LICENSE")
    yield "TinySHA1", runtime, opening_comment(third / "crypto" / "TinySHA1.hpp")
    yield ("sha256 by Stephan Brumme (zlib)", runtime,
           opening_comment(third / "crypto" / "sha256.cpp") + "\n\n" + ZLIB)
    yield "Rijndael (public domain)", runtime, opening_comment(third / "crypto" / "rijndael-alg-fst.c")
    yield "stb_image (MIT or public domain)", runtime, stb(third / "stb" / "stb_image.h")
    yield "RenderDoc's application interface (MIT)", runtime, opening_comment(third / "renderdoc" / "renderdoc_app.h")
    yield "Vulkan Memory Allocator (MIT)", both, text(third / "vulkan-memory-allocator" / "LICENSE.txt")
    yield ("glslang (BSD 3-Clause, BSD 2-Clause, MIT, Apache 2.0 and others)", gpu,
           text(third / "glslang" / "LICENSE.txt"))
    yield "Vulkan-Headers (MIT or Apache 2.0)", both, text(third / "vulkan-headers" / "LICENSES" / "MIT.txt")
    yield "SPIRV-Headers (MIT and others)", gpu, text(third / "spirv-headers" / "LICENSE")
    yield "AMD's shader checksum (MIT)", "In: rexgpu-xenos.dll.", text(own / "amd-shaderutils.txt")
    yield ("extract-xiso (BSD-style)",
           "In: the Windows setup only, which unpacks your disc with it; it isn't installed.\n"
           "Source: https://github.com/XboxDev/extract-xiso", text(own / "extract-xiso.txt"))


def build(sdk, third):
    parts = list(sections(sdk, third))
    out = [INTRO, "Contents", ""]
    out += [f"  {i:2}. {title}" for i, (title, _, _) in enumerate(parts, 1)]
    for i, (title, note, body) in enumerate(parts, 1):
        out += ["", "", LINE, f"{i}. {title}", LINE, "", note]
        if body:
            out += ["", "-" * 100, "", body]
    return "\n".join(out) + "\n"


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--sdk", type=pathlib.Path, required=True)
    p.add_argument("--submodules", type=pathlib.Path)
    p.add_argument("--check", action="store_true")
    a = p.parse_args()
    new = build(a.sdk, a.submodules or a.sdk / "thirdparty")
    if a.check:
        same = OUT.exists() and read(OUT) == new
        print("up to date" if same else f"{OUT.name} is out of date: run this script without --check")
        return 0 if same else 1
    OUT.write_text(new, encoding="utf-8", newline="\n")
    print(f"{OUT.name}: {len(new)} characters")
    return 0


if __name__ == "__main__":
    sys.exit(main())
