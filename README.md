# Ludo Wood Edition

A lightweight 4-player Ludo game built in **C++17** with **raylib 5.5**, compiled as a native Android APK (`arm64-v8a`) via GitHub Actions.

## Features
- Wooden tabletop UI with active-turn highlighting on both the yard and seat bar
- Center-mounted interactive dice (tap to roll) with roll animation and authentic pip layouts
- 4-player support (Red, Blue, Yellow, Green) — mix any seat between **Human** and **AI**
- 3 AI difficulty levels: **Easy**, **Normal**, and **Hard**
- Synthesized sound effects (no external audio assets required)


(NOTE:YOU CAN SEE CODE , EDIT , AND DOWNLOAD THE FILE BUT YOU SHOULDN'T DISTRIBUTE IT INTENTIONALLY WITHOUT THE CREDITS.)


## Download (Android)
Grab the latest `LudoWood.apk` from the **Releases** section (`Ludo-wood-1.2`).

## Build
- **Android:** Built automatically via `.github/workflows/build.yml` using raylib 5.5 and the Android NDK (`NativeActivity`).
- **Desktop:**
  - Linux: `g++ -std=c++17 -O2 main.cpp -o ludo -lraylib -lGL -lm -lpthread -ldl -lrt -lX11`
  - Windows: `g++ -std=c++17 -O2 main.cpp -o ludo.exe -lraylib -lopengl32 -lgdi32 -lwinmm`
  - macOS: `clang++ -std=c++17 -O2 main.cpp -o ludo $(pkg-config --cflags --libs raylib)`

   ©2026 AAAMODZ. All Rights Reserved.

  (NOTE:YOU CAN SEE CODE , EDIT , AND DOWNLOAD THE FILE BUT YOU SHOULDN'T DISTRIBUTE IT INTENTIONALLY WITHOUT THE CREDITS.)
