# ForceAutoHDR Portable

ForceAutoHDR Portable forces Windows 11 Auto HDR on for individual games and lets you set the HDR intensity from 0 to 100%. Select **Add game**, choose the game executable and save. Leave **Set HDR intensity** unchecked to keep the current setting. **Remove** clears the override for that executable name and keeps the saved intensity.

I rewrote [ForceAutoHDR](https://github.com/7gxycn08/ForceAutoHDR) in C++ to make it a single portable executable with a native Windows 11 UI and Mica. I reused the registry method and values. All code and the app icon are new.

Use the x64 Native Tools Command Prompt for Visual Studio 2022 or later with Desktop development with C++, Windows 11 SDK 10.0.22621 or later and CMake 3.22 or later. Run `cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release`, then `cmake --build build`. Run `build\ForceAutoHDR.exe`.
