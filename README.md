# shadPS4 - Rogue One VR Mission

A Windows build of [shadPS4](https://github.com/shadps4-emu/shadPS4) that plays **Rogue One: X-wing VR Mission**, the PlayStation VR mission of *Star Wars Battlefront* (2015, CUSA00640), on a PC.

**Built on [AstroQuest](https://github.com/bigmak94/AstroQuest) by bigmak94.** Its PlayStation VR support was moved to shadPS4 0.21 and then changed for Battlefront. See [Thanks](#thanks).

- Plays in a real headset through OpenXR.
- Plays on the monitor with a simulated headset if there is none.
- Works as a custom version in shadPS4 QtLauncher. What the mission needs is built in.
- Starts the game directly at the VR mission's menu.
- Eight picture sizes, up to 2880x3240 for each eye, chosen in QtLauncher.

This is an unofficial fork. It is not connected to the shadPS4 team, Sony, EA, DICE or Lucasfilm. Please don't report its problems to shadPS4.

## State

The whole mission has been played from start to finish in a headset, at a steady 60 fps, on one PC:

| | |
|---|---|
| Processor | AMD Ryzen 9 5900X |
| Graphics card | NVIDIA GeForce RTX 3080 Ti |
| Headset | Samsung Odyssey+, Windows Mixed Reality, Meta Quest 2, set to 60 Hz |
| Game | CUSA00640, update 01.12 |

Other graphics cards, headsets, refresh rates and releases of the game are untested.

**Known problems**

- Voices and effects can break up or fade for some seconds in busy fights.
- Some sounds are cut short.
- Every sound comes from the middle: direction is not worked out yet.
- The headset is kept in step with the game only near 60 Hz (57 to 63).

## What you need

- Windows 10 or 11, 64-bit, and the [Visual C++ runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe)
- [shadPS4 QtLauncher](https://github.com/shadps4-emu/shadps4-qtlauncher/releases), set up with your console's system modules
- Your own copy of *Star Wars Battlefront* (CUSA00640) with update 01.12
- The *Rogue One: X-wing VR Mission* add-on, in the launcher's add-on folder under `CUSA00640`
- A controller

No game files, system modules or keys are included here.

## Installing

1. Unzip everything into a folder of its own. Keep the files together.
2. In QtLauncher open **Version Manager**, choose **Add Custom**, pick `shadPS4-Rogue_One_VR_Mission.exe` and give it a name. It is then the selected version.
3. Run `Patch-GameFile-to-Boot-to-VR-Mission.cmd` (see below). This is needed once.
4. Run `Install-Resolution-Patches.cmd` (see below) if you want a sharper picture.
5. For a real headset, start its software first and set it to 60 Hz if it can do that.
6. Start Battlefront in QtLauncher.

Without the launcher: `shadPS4-Rogue_One_VR_Mission.exe -g "C:\path\to\CUSA00640\eboot.bin"`

### Patch-GameFile-to-Boot-to-VR-Mission

**What it does:** makes Battlefront open at the X-wing VR mission's menu instead of its normal menu. It changes one settings file in your copy of the game, `Patch\initfs_Gen4b`, and keeps the original beside it as `initfs_Gen4b.original`.

**How to use it:**

1. Close the game.
2. Double-click `Patch-GameFile-to-Boot-to-VR-Mission.cmd`.
3. Paste the path of the game's folder, the one with `eboot.bin` in it (usually called `CUSA00640`), and press Enter. It remembers the folder for next time.
4. It says *Done* when Battlefront is ready.

**To go back to the normal menu:** open a command prompt in this folder and run `Patch-GameFile-to-Boot-to-VR-Mission.cmd -Undo`.

### Install-Resolution-Patches

**What it does:** adds the picture sizes to QtLauncher's **Cheats / Patches** window. It only copies a patch file into the launcher's `patches` folder. It does not change the game.

**How to use it:**

1. Open QtLauncher and leave it open.
2. Double-click `Install-Resolution-Patches.cmd`.
3. In QtLauncher, right click Battlefront and choose **Cheats / Patches**.
4. Open the **Patches** tab and pick `Rogue One VR X-Wing Mission.xml`.
5. Tick **one** size, press **Save** and start the game.

To change the size, close the game, tick another one instead and save. To add the file by hand, copy the folder `patches\Rogue One VR` into the `patches` folder of QtLauncher's user folder.

| Patch | Each eye | |
|---|---|---|
| Resolution 1 | 960x1080 | As on the PS4. Also used when nothing is ticked |
| Resolution 2 | 1152x1296 | |
| Resolution 3 | 1344x1512 | The most the game itself uses |
| Resolution 4 | 1440x1620 | About a Samsung Odyssey+ panel |
| Resolution 5 | 1632x1836 | |
| Resolution 6 | 1920x2160 | Four times the work of 1. The whole mission was played at this size |
| Resolution 7 | 2400x2700 | Experimental. Six times the work, and about 1.5 GB more memory |
| Resolution 8 | 2880x3240 | Experimental. Nine times the work, and about 3 GB more memory |

This is the size the game really draws, not a picture scaled up afterwards. If the game drops below 60 fps, go down a step.

## Controls

| | |
|---|---|
| Hold OPTIONS, or press Home | Reset the view |
| Right mouse button and drag, or swipe the touchpad | Look around (simulated headset) |
| F8 | Both eyes or one (monitor) |
| F9 / F10 | Zoom out / in (monitor) |

## Built-in settings

These apply only to CUSA00640. Set the variable yourself to choose something else.

| Setting | Value | Meaning |
|---|---|---|
| `SHADPS4_VR` | `1` | PlayStation VR is connected |
| `SHADPS4_OPENXR` | `1` | Look for a real headset; `0` always uses the monitor |
| `SHADPS4_VR_FOLLOW_DISPLAY` | `0` | The simulated headset keeps its own time |
| `SHADPS4_MIRROR_WIDTH` | `3072` | Width of the picture on the monitor |
| Readbacks | Precise | Used if they are off in the launcher's settings |

## The change to the game file

The patch tool contains only the changes, not the file. It checks that it has the original first, and changes five places in `Patch\initfs_Gen4b`:

- the start level, from the front end to `XP_VR/Levels/Space/Space_VR/Space_VR`, with its start point `FrontEndFlow`
- the difficulty the mission's own menu would set
- changing picture size, off: it made the picture shake from side to side
- the two lengths in the file that follow from that

`FrontEndFlow` can be replaced by one of the mission's other start points: `HangarScene`, `LevelStart`, `Asteroids`, `ChaseScene`, `BattleScene` or `Epilogue`. `BattleScene` is tested.

## Building

You need Visual Studio 2022 with the C++ and Clang tools.

```
git clone --recursive <this repository>
cd <its folder>
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DENABLE_OPENXR=ON
cmake --build build --target shadps4
```

Run these in an *x64 Native Tools Command Prompt*. GitHub can also build it: **Actions > Windows build > Run workflow**.

## What was changed

The repository starts from the official tag `v.0.21.0` and keeps its history. On top of it come:

1. **PlayStation VR support**, largely from AstroQuest: headset, tracking, camera and social screen, and the OpenXR host.
2. **The Battlefront mission:** the simulated headset, a fix for black flicker, bounds on copies between pictures of different sizes, keeping the game, the display and the headset to the same 60 Hz, 3D sound that plays, and the settings above.
3. **Picture sizes and stability:** the resolution patches, the memory the largest sizes need, and a fix for a crash in the options menu.

Some of the fixes are made for this one game, so they are not meant for the official project. AI tools wrote much of this code. It was tested by playing.

## Thanks

**[bigmak94](https://github.com/bigmak94), for [AstroQuest](https://github.com/bigmak94/AstroQuest).** Most of the PlayStation VR support in this build comes from that project, which brought *ASTRO BOT Rescue Mission* to PC VR and the Quest 3. Without it, this would not exist. Thank you!

Thanks also to:

- The [shadPS4](https://github.com/shadps4-emu/shadPS4) team and contributors, who made the emulator everything here is built on
- [zenithblue-oss/shadps4-arm64](https://github.com/zenithblue-oss/shadps4-arm64), the version of shadPS4 that AstroQuest started from
- [evertec82](https://github.com/evertec82), [elliotttate](https://github.com/elliotttate), [ODevStudio](https://github.com/ODevStudio) and [Clodo76](https://github.com/Clodo76), for their contributions to AstroQuest
- The [Khronos Group](https://www.khronos.org/), for Vulkan and the [OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK) (Apache 2.0)

None of them are responsible for this build. Please report its problems here, not to them.

## Licence

GPL-2.0-or-later, like shadPS4 and AstroQuest: see [LICENSE](LICENSE). If you pass on the exe, you have to offer this source with it.

*Star Wars* and *Battlefront* belong to their owners. No game files are included.
