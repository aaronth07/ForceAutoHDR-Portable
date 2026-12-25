# ForceAutoHDR Portable

ForceAutoHDR Portable forces Windows 11 Auto HDR on for individual applications, and allows you to independently control the AutoHDR intensity without globally re-enabling it and changing from gamebar.

Inspired by [ForceAutoHDR](https://github.com/7gxycn08/ForceAutoHDR), written in C++ to make it significantly smaller, a single portable executable, and with a native Windows 11 UI and Mica.

Disclaimer: This is pure AI slop/vibe code. I use Force Auto HDR a lot, didn't like having to renable globally in game bar just to change intensity (which also messes up RTXHDR), and didn't like the fact that the original application took hundreds of files and a full installation to do one simple registry edit. So here you go, pure C++ slop rewrite.

Use the x64 Native Tools Command Prompt for Visual Studio 2022 or later with Desktop development with C++, Windows 11 SDK 10.0.22621 or later and CMake 3.22 or later. Run `cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release`, then `cmake --build build`. Run `build\ForceAutoHDR.exe`.

_SlopUI:_

<img width="514" height="420" alt="image" src="https://github.com/user-attachments/assets/c2f6c1c8-8c5e-4a13-a6df-4cb9e5f4fa82" />
