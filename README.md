# Helm and Hood

An SKSE plugin for Skyrim Special Edition. Your character takes their helmet off by hand and hangs it on their belt, or lets their hood down, and puts it back on the same way. There is no ESP and there are no scripts or extra models: hoods are folded from the mesh you are wearing.

## How it works

| File | What it does |
| --- | --- |
| `src/Session.cpp` | Decides what happens: input, equipping, saving, the stages of each move |
| `src/PoseHook.cpp` | Puts the pose on the player's skeleton after the game has animated it, and leaves bones moved by HDT-SMP alone |
| `src/Body.h`, `src/Helm.h`, `src/Unmask.h`, `src/Lower.h` | The arm solver and the moves themselves |
| `src/Hood.h`, `src/Drape.cpp` | Folds a hood as cloth and draws it |
| `src/Hair.h` | Tells hair from cloth, and shows it again once the helmet is off |
| `src/Sway.h` | The light movement of a lowered hood |
| `src/Rig.cpp` | The copy of the helmet that hangs on the belt |
| `src/Menu.cpp` | The settings page, if SKSE Menu Framework is installed |

`Vec.h`, `Body.h`, `Helm.h`, `Hood.h`, `Lower.h`, `Sway.h` and `Unmask.h` use no game types, so the programs in `test` run them outside the game. They read skeleton and mesh points exported from your own game files, which are not included.

## Building

You need Visual Studio 2022 with C++, CMake 3.25 or newer, and vcpkg.

```
git clone --branch v16.5.0 --recurse-submodules https://github.com/alandtse/CommonLibSSE-NG extern/CommonLibSSE-NG
cmake -S . -B build -G "Visual Studio 17 2022" -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
cmake --build build --config Release --target NGSHelmet
```

The files keep the working name, NGSHelmet. The result is `build/Release/NGSHelmet.dll`. It goes into `Data/SKSE/Plugins` with `dist/SKSE/Plugins/NGSHelmet.json`.

## Licence

GPL-3.0-or-later, with the exceptions in `EXCEPTIONS.md`. See `LICENSE`. The plugin is built on [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG), which has the same licence.

SKSE Menu Framework is optional. The plugin looks up its functions when the game runs and includes none of its code.
