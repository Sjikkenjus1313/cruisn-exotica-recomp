# Third-Party Notices

Cruis'n Exotica Recomp incorporates or links with the following third-party open-source projects:

1. **Mupen64Plus RSP-HLE (`third_party/mupen64plus-rsp-hle`)**
   - License: GNU General Public License v2.0 or later (GPL-2.0-or-later)
   - Used for Nintendo N_Audio (`n_aspMain` / `alist_naudio.c`) audio list synthesis.
   - Upstream: https://github.com/mupen64plus/mupen64plus-rsp-hle

2. **N64Recomp**
   - Used as a build-time static recompiler to translate user-provided N64 MIPS ROM segments into C source files locally during build.
   - Upstream: https://github.com/N64Recomp/N64Recomp

3. **SDL2**
   - License: zlib License
   - Used for cross-platform windowing, OpenGL 3.3 Core context creation, audio output, and keyboard/gamepad input.
   - Upstream: https://www.libsdl.org/

4. **MSYS2 / MinGW-w64 UCRT64 Runtime Libraries (Windows Portable Binary Release Only)**
   - `SDL2.dll`, `SDL3.dll`, `libiconv-2.dll`, `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`
   - Bundled in the Windows portable ZIP release under their respective open-source licenses (zlib, LGPL-2.1, GPL-3.0 with GCC Runtime Library Exception, MIT/BSD).
