# ForceAutoHDR Portable

ForceAutoHDR Portable forces Windows 11 Auto HDR on for individual applications, and allows you to independently control the AutoHDR intensity without globally re-enabling it and changing from gamebar.

Inspired by [ForceAutoHDR](https://github.com/7gxycn08/ForceAutoHDR), written in C++ to make it significantly smaller, a single portable executable, and with a native Windows 11 UI and Mica.

Use the x64 Native Tools Command Prompt for Visual Studio 2022 or later with Desktop development with C++, Windows 11 SDK 10.0.22621 or later and CMake 3.22 or later. Run `cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release`, then `cmake --build build`. Run `build\ForceAutoHDR.exe`.
