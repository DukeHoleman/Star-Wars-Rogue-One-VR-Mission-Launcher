# shadPS4 - Battlefront VR

A Windows build of [shadPS4](https://github.com/shadps4-emu/shadPS4) that plays **Rogue One: X-wing VR Mission**, the PlayStation VR mission of *Star Wars Battlefront* (2015, CUSA00640), on a PC.

- Plays in a real headset through OpenXR.
- Plays on the monitor with a simulated headset if there is none.
- Works as a custom version in shadPS4 QtLauncher. What the mission needs is built in.
- Can start the game directly at the VR menu.

This is an unofficial fork. It is not connected to the shadPS4 team, Sony, EA, DICE or Lucasfilm. Please don't report its problems to shadPS4.

## State

The whole mission has been played from start to finish in a headset, at a steady 60 fps, on one PC:

| | |
|---|---|
| Processor | AMD Ryzen 9 5900X |
| Graphics card | NVIDIA GeForce RTX 3080 Ti |
| Headset | Samsung Odyssey+, Windows Mixed Reality, set to 60 Hz |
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

## Setting it up

1. Put `shadPS4-Battlefront-VR.exe` in a folder of its own.
2. In QtLauncher open **Version Manager**, choose **Add Custom**, pick the exe and give it a name. It is then the selected version.
3. Run `Patch-GameFile.cmd` and give it the game's folder. Battlefront then starts at the VR menu instead of its normal one. `Patch-GameFile.cmd -Undo` puts the original back.
4. For a real headset, start its software first and set it to 60 Hz if it can do that.
5. Start Battlefront in QtLauncher.
6. For a sharper picture, close the game and run `Resolution.cmd`.

Without the launcher: `shadPS4-Battlefront-VR.exe -g "C:\path\to\CUSA00640\eboot.bin"`

## Sharper picture

`Resolution.cmd` sets the size the game draws for each eye. This is the picture the headset gets, not something scaled up afterwards.

| Setting | Each eye | |
|---|---|---|
| 1.0 | 960x1080 | As on the PS4 |
| 1.2 | 1152x1296 | |
| 1.4 | 1344x1512 | The most the game itself uses |
| 1.5 | 1440x1620 | About a Samsung Odyssey+ panel |
| 1.7 | 1632x1836 | |
| 2.0 | 1920x2160 | Four times the work of 1.0. The whole mission was played at this size |
| 2.5 | 2400x2700 | Experimental. Six times the work, and about 1.5 GB more memory |
| 3.0 | 2880x3240 | Experimental. Nine times the work, and about 3 GB more memory |

If the game drops below 60 fps, go down a step. Without questions: `Patch-GameFile.cmd -Scale 1.4`.

### From QtLauncher

The same sizes are there as patches. With QtLauncher open, run `Install-Patches.cmd`. Then right click the game, choose **Cheats / Patches**, open the **Patches** tab, pick `Rogue One VR X-Wing Mission.xml`, tick **one** size and press **Save**. It goes before the size set by `Resolution.cmd`; with none ticked, that one is used.

To add them by hand, copy the folder `patches/Rogue One VR` into the `patches` folder of QtLauncher's user folder. The game must have been through `Patch-GameFile.cmd`.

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

The repository starts from the official tag `v.0.21.0` and keeps its history. Two commits follow:

1. **PlayStation VR support:** headset, tracking, camera and social screen, and the OpenXR host.
2. **The Battlefront mission:** the simulated headset, a fix for black flicker, bounds on copies between pictures of different sizes, keeping the game, the display and the headset to the same 60 Hz, 3D sound that plays, and the settings above.

Some of the fixes are made for this one game, so they are not meant for the official project. AI tools wrote much of this code. It was tested by playing.

## Credits and licence

- [shadPS4](https://github.com/shadps4-emu/shadPS4) and its contributors, who made the emulator
- The `zenithblue-oss/shadps4-arm64` and AstroQuest forks, where parts of the PlayStation VR support come from
- [OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK) by the Khronos Group (Apache 2.0)

GPL-2.0-or-later, like shadPS4: see [LICENSE](LICENSE). If you pass on the exe, you have to offer this source with it.

*Star Wars* and *Battlefront* belong to their owners.
