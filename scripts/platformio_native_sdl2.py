"""Resolve host SDL2 include and library paths for PlatformIO native builds (macOS/Linux/Windows)."""

import os
import platform

Import("env")  # noqa: F821 - injected by PlatformIO (SCons)


def _has_sdl2(prefix):
    return bool(prefix) and os.path.isdir(os.path.join(prefix, "include", "SDL2"))


def _darwin_prefix():
    candidates = [os.environ.get("HOMEBREW_PREFIX"), "/opt/homebrew", "/usr/local"]
    return next((prefix for prefix in candidates if _has_sdl2(prefix)), None)


def _windows_prefix():
    candidates = [os.environ.get("MINGW_PREFIX")]
    for base in ("C:/msys64", "C:/msys2"):
        for flavour in ("mingw64", "ucrt64", "clang64"):
            candidates.append(os.path.join(base, flavour))
    return next((prefix for prefix in candidates if _has_sdl2(prefix)), None)


_system = platform.system()

if _system == "Darwin":
    _prefix = _darwin_prefix()
elif _system == "Windows":
    _prefix = _windows_prefix()
else:
    _prefix = None

if _prefix:
    env.AppendUnique(CPPPATH=[os.path.join(_prefix, "include"), os.path.join(_prefix, "include", "SDL2")])
    env.AppendUnique(LIBPATH=[os.path.join(_prefix, "lib")])
    if _system == "Darwin":
        env.AppendUnique(LINKFLAGS=["-Wl,-framework,Cocoa"])
elif _system in ("Darwin", "Windows"):
    print(
        "platformio_native_sdl2: no SDL2 installation found. Install it "
        "(macOS: brew install sdl2) or add include/lib paths in platformio.ini."
    )
