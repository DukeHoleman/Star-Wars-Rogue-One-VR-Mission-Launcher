# Star Wars Rogue One VR Mission Launcher

Play **Rogue One: X-wing VR Mission**, the PlayStation VR mission of *Star Wars Battlefront* (2015, CUSA00640), on a Windows PC: in a VR headset, or on your monitor without one. This is a launcher together with its own build of the PS4 emulator [shadPS4](https://github.com/shadps4-emu/shadPS4).

**Built on [AstroQuest](https://github.com/bigmak94/AstroQuest) by bigmak94.** Its PlayStation VR support was moved to shadPS4 0.21 and then changed for Battlefront. See [Thanks](#thanks).

**Made with Claude AI.** Everything I, Duke Holeman, have done on this project was done with [Claude](https://claude.ai), the AI made by Anthropic: the code that was added and changed, the launcher, the fixes and this page. I decided what it should do and tested it by playing. shadPS4 and AstroQuest are the work of their own authors.

- Plays in a real PC VR headset through OpenXR, or as an ordinary 16:9 game on the desktop.
- Comes with its own launcher: choose your files once, press **BUILD**, then **PLAY**.
- Makes a small copy with only what the mission needs, about 9 GB instead of more than 40.
- Opens directly at the VR mission's menu. Leaving the mission closes the game.
- Eight picture sizes for a headset, up to 2880x3240 for each eye, and 1280x720 to 3840x2160 on the desktop.
- Up to 90 frames a second in a headset and 165 on the desktop. The original runs at 60.
- Shows whether your headset is found, and which one it is.
- Plays with a gamepad, a flight stick, or keyboard and mouse, and switches between them while you fly.
- Optional: roll the X-wing, which the original mission never let you do, and turn faster than it allows. **ORIGINAL**, under **OPTIONS**, makes it play as on the PS4 again.

What is new in each version: [CHANGELOG.md](CHANGELOG.md).

This is an unofficial fork. It is not connected to the shadPS4 team, Sony, EA, DICE, Lucasfilm or Anthropic. Please don't report its problems to shadPS4.

**No game files are included.** The launcher's music, sounds and artwork come from your own copy of the game too. None of it is in the download.

## State

The whole mission has been played from start to finish in a headset on one PC: at a steady 60 fps, and at 90 fps, which it now holds in the busiest battle too, apart from a short hitch now and then. On the desktop it held close to 120 fps at 2560x1440.

| | |
|---|---|
| Processor | AMD Ryzen 9 5900X |
| Graphics card | NVIDIA GeForce RTX 3080 Ti |
| Headset | Samsung Odyssey+, Windows Mixed Reality, Meta Quest 2 at 60 Hz; Samsung Odyssey+ at 90 Hz |
| Game | CUSA00640, update 01.12 |

Other graphics cards, headsets and releases of the game are untested, and so are 72 and 80 fps.

**Known problems**

- Sounds keep to their side of the ship: they do not follow your head yet when you look around.
- Sounds above and below you are not told apart from those at your height.
- The headset has to refresh as often as the frame rate you choose, or the picture judders.

## What you need

- Windows 10 or 11, 64-bit, and the [Visual C++ runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe)
- A PC VR headset whose software supports OpenXR with Vulkan. The desktop mode needs none
- A controller, a flight stick, or keyboard and mouse
- About 10 GB of free space
- Dumped from your own console:
  - *Star Wars Battlefront* (CUSA00640) with update 01.12
  - The free *Rogue One: X-wing VR Mission* add-on
  - The system modules listed below

### System modules

These come from your PS4's firmware. Put them in one folder, usually called `sys_modules`. **The mission uses only the first three:**

| File | |
|---|---|
| `libSceRtc.sprx` | Used. The launcher needs this one to accept the folder |
| `libSceSystemGesture.sprx` | Used |
| `libSceLibcInternal.sprx` | Used |
| `libSceNgs2.sprx` | Not used by the mission so far |
| `libSceJson.sprx` | Not used by the mission so far |
| `libSceJson2.sprx` | Not used by the mission so far |
| `libSceUlt.sprx` | Not used by the mission so far |
| `libSceXml.sprx` | Not used by the mission so far |
| `libSceFont.sprx` | Not used by the mission so far |
| `libSceFontFt.sprx` | Not used by the mission so far |
| `libSceFreeTypeOt.sprx` | Not used by the mission so far |
| `libSceAudiodec.sprx` | Not used by the mission so far |

The launcher copies those it finds and ignores everything else in the folder. If `libSceSystemGesture` or `libSceLibcInternal` is missing, the emulator uses a replacement of its own. The mission has not been tested that way, so get all three if you can.

## Installing

1. Download `Star.Wars.Rogue.One.VR.Mission.Launcher.zip` from [Releases](../../releases/latest) and unzip it into a normal folder, not *Program Files*. Open the folder **Star Wars Rogue One VR Mission Launcher**.
2. Start `Star Wars Rogue One VR Mission Launcher.exe`. Windows may warn you because the program is not signed: choose **More info > Run anyway**.
3. Choose your folders. Each one says **Found** when it is right.

   | Box | Folder |
   |---|---|
   | Battlefront (PS4) | Your game, `CUSA00640`. The one with `Data` in it |
   | Update 01.12 | Only if your update is in a folder of its own |
   | Rogue One: X-wing VR Mission | The add-on's folder, or the `addcont` folder it is in |
   | PS4 system modules | The folder with the files listed above |

4. Press **BUILD** and wait. This is needed once.

Your own files are only read, never changed. Everything the launcher makes stays in its own folder, so you can move that folder anywhere. To remove it all, delete the folder.

## Playing

1. Connect your headset and start its software. Set it to 60 Hz if it can do that, or choose another frame rate in step 3.
2. Start the launcher. It says **VR Headset Found** with your headset's name. Without a headset, PLAY stays gray until you choose **DESKTOP**.
3. Choose a picture size, a frame rate and your player name, and press **PLAY**.

If you use SteamVR, start it before you press PLAY.

| Each eye | |
|---|---|
| 960x1080 | As on the PS4 |
| 1152x1296 | |
| 1344x1512 | The most the game itself uses |
| 1440x1620 | About a Samsung Odyssey+ panel |
| 1632x1836 | |
| 1920x2160 | Four times the work of the first. The whole mission was played at this size |
| 2400x2700 | Six times the work, and about 1.5 GB more memory |
| 2880x3240 | Experimental. Nine times the work, and about 3 GB more memory |

This is the size the game really draws, not a picture scaled up afterwards. If the game does not keep up, go down a step or two. If that changes nothing, your processor is the limit: choose a lower frame rate.

**Frame rate:** **AUTO** makes as many frames as your headset shows. Or choose 60, 72, 80 or 90, and set the headset to the same number of Hz. The original runs at 60, and 90 takes a fast processor. The mission itself runs at the same speed whatever you choose.

While you play in the headset, the monitor shows one ordinary 16:9 picture of what you see. It is cut out of the left eye's picture, so it takes nothing away from the headset. F8 shows both eyes instead.

### On the desktop

Choose **DESKTOP** instead of **VR HEADSET** to play without a headset. The game then draws one ordinary 16:9 picture, without the round edges a headset has, and the list offers the usual sizes from 1280x720 to 3840x2160. The two largest are experimental. Tick **FULLSCREEN** to start without a window; F11 switches while you play. The frame rate can be 60, 90, 120, 144 or 165; your monitor has to refresh at least that often to show it all.

If a headset is connected, close Mixed Reality Portal, or the software of your headset, before you play on the desktop. It runs beside the game otherwise and takes some of its time.

In the hangar you choose things by looking at them: turn your head with either stick or the mouse. With a controller or a flight stick, left and right on the D-pad or the hat go from one to the next. R3, or F on the keyboard, faces the front again. Once you fly, the sticks only fly.

How much you see is set by `fov` in `user\desktop.ini`, which is made the first time you play this way: 90 degrees from top to bottom, 40 to 100. To keep your head still while you steer, switch **HEAD TILT** off under **OPTIONS**. In the same file, `head` is how much your head turns while you steer, in percent: 100 is the usual, 200 is twice as much.

**Updates:** the launcher looks for a new version here when it starts, or when you press **Check for updates**. If there is one, press **UPDATE TO** to install it. Your built game, settings and saves stay.

## Controls

| | |
|---|---|
| Hold OPTIONS, or press Home | Reset the view. The message that asks you to is hidden: it came up too often when you only looked around |
| F9 / F10 | Zoom out / in (on the monitor) |
| F8 | With a headset: one 16:9 picture on the monitor, or both eyes |
| D-pad up, or R on the keyboard | The targeting computer in the cockpit, up or down. **CONTROLS**, under **OPTIONS**, changes the button |

**Gamepad:** press **OPTIONS**, then **CONTROLS**, and choose **CONTROLLER** to say which stick does what, or to reverse one. **SAVE** keeps it as a profile. Two come with the launcher:

| Profile | Left stick | Right stick |
|---|---|---|
| *Default* | Energy Distribution, and roll sideways | Aim |
| *Alternate* | Energy Distribution, and aim left and right | Aim up and down, and roll sideways |

Rolling only works with **ROLL** switched on, see below. The sticks change places in the menus too; the D-pad always works there.

**NO DEAD ZONE** (under **OPTIONS**) is for the gamepad only: a flight stick never has one. The game ignores the first 22% of its sticks. Switched on, they work from the middle. If the X-wing then turns by itself, your gamepad's stick is worn: switch it off again.

All of these are also in the game: pause and choose **PC OPTIONS**. What you change there counts for the launcher too. The resolution in a headset and the control delay change the next time you start the game, everything else at once, also the frame rate on the desktop and how large the window is. The resolution on the desktop is only set in the launcher. **VR OPTIONS** in there also has what the window on your desktop shows while you play in the headset.

**ROLL** (also under **OPTIONS**) lets you roll the X-wing with the left stick sideways, or by twisting a flight stick. The original mission has the input for it but never uses it. The further you go, the faster it rolls, and when you let go it stays as it is. The original always pulls the ship back to level: switched off, it does so again. It is off at first: rolling in VR can make you feel sick.

**Auto Level** works while **ROLL** is on. Hold its button for one second and the X-wing comes back to level and stays there. Press it once, or roll further than 45 degrees, and it is off again. The button is R3, or button 10 on the T.Flight Hotas 4, and can be changed under **OPTIONS**, **CONTROLS**.

**ROLL SPEED** (under **OPTIONS**) lets the X-wing roll up to 25 percent faster, while **ROLL** is on. How it turns when you aim stays as in the original. In a headset, rolling faster can make you feel sick.

**Roll Stick** (in the game, under **PC OPTIONS**, **GAMEPLAY**) is the thumbstick of a controller that rolls. **Left** is the usual. With **Right**, the left stick aims left and right instead, and the right one still aims up and down. The picture of the controller in the pause menu shows it the way you set it. **Invert Roll**, below it, makes the X-wing roll the other way around, whatever you play with. If you also reversed Roll under **CONTROLS** in the launcher, the two cancel each other out.

**AIM SPEED** (under **OPTIONS**) lets the X-wing turn up to 25 percent faster to where you aim. How fast it rolls stays the same. In a headset, turning faster can make you feel sick.

**CONTROL DELAY** (under **OPTIONS**) is how late you see the world. The game shows everything 0.1 seconds after it happens, so that all movement is even, and your steering feels that much slower. **SHORT**, the usual here, makes it 0.05 seconds, and **SHORTEST** 0.03. If ships jump or stutter, go back a step.

**HEAD MOVEMENT** (under **OPTIONS**) is for a headset. When the ship speeds up, brakes or turns, the game pushes your head up, down, back or to the side in the cockpit, up to 15 centimeters. Pulling up can lift it through the roof. **OFF**, the usual here, keeps your head where it is, and **ORIGINAL** is as on the PS4. With **OFF**, the cockpit tips a little further around you when you pull up or push down. You can always move it yourself.

**ORIGINAL** (at the bottom of **OPTIONS**) sets the controls back to how the mission plays on the PS4, in one press: **ROLL**, **NO DEAD ZONE** and **HEAD TILT** are switched off, the roll speed and the aim speed are the normal ones, **Invert Roll** is off, the delay and the head movement are the original ones, and the ship comes back to level by itself. Your buttons, frame rate and picture size stay as you chose them.

### Keyboard and mouse

On the desktop they work as soon as you click in the game or press one of these keys, and a gamepad or flight stick takes over again when you use it. To have them play from the start, press **OPTIONS**, then **CONTROLS**, and choose **KEYBOARD + MOUSE**.

In a headset they only work if you choose them there. You look around with your own head, so the mouse only steers and Free Look does nothing. In the hangar and in the pause menu, look at a button and click. In the pause menu, W, A, S and D, the arrow keys and the mouse wheel go from one option to the next as well. The game's window has to be the active one on your PC.

Every key can be changed there: click a white box, then press the key or mouse button you want. **DEFAULT KEYS** puts them all back. Mouse speed and up and down reversed are set there too.

| | |
|---|---|
| Mouse | Aim. In menus on the desktop: look around |
| Left mouse button | Fire. In menus: select |
| Right mouse button | Soft Lock (hold). In menus: back |
| Mouse wheel | In the pause menu: the next or the previous option |
| Space | Free Look (hold): the mouse turns your head while you fly, and it comes back when you let go |
| W / S | Energy Distribution: faster / slower |
| A / D | Roll |
| Q | Shield |
| Middle mouse button | Missile |
| Left Shift | Boost |
| F | Auto Level (hold) |
| Enter / Backspace | Select / back |
| Tab | Options menu |
| Arrow keys | D-pad |
| Esc | Free the mouse. Click in the game to go on |

On the desktop, the pause menu works like the hangar, also in the middle of a flight: look around freely, and look at a button to choose it. A small ring with an arrow shows when one is near, and a target when you look at it.

### Flight stick

The mission itself only knows the gamepad. The launcher can have a flight stick play the gamepad instead. It was made for the Thrustmaster T.Flight Hotas 4, with its switch on **PC**. Others that Windows shows as a joystick, with up to six axes and 32 buttons, may work too.

1. Plug it in. In the launcher, press **OPTIONS**, then **CONTROLS**, and choose **FLIGHT STICK**.
2. Move the stick and press its buttons to see what they do.
3. Click a white box to give something else that job, or **REVERSE** to turn an axis around. Leave *Aim up and down* as it is and reverse the stick in the game's own options instead: otherwise the stick in the cockpit moves the wrong way.
4. **SAVE** keeps your controls as a profile. Two come with the launcher: *Default (T.Flight Hotas 4)*, and *Standard*, which any other stick begins with. Check that one before you fly.

The stick works from its very middle, and Energy Distribution is always where your throttle is. Both are done in memory: no game file is changed.

A gamepad can stay connected. Whichever you used last plays, and it switches while you fly: with the gamepad, its left stick sets Energy Distribution as usual, and once you move the flight stick or its throttle, that is in charge again.

## If something goes wrong

- **No VR Headset Found:** check that your headset's software is running and that it is the active OpenXR runtime of Windows. The launcher keeps looking by itself.
- **A folder is not accepted:** the red words beside it say what is missing.
- **BUILD says a file was changed:** the launcher needs unchanged files of CUSA00640 with update 01.12.
- **The game closes right after it starts:** press **LOG** in the launcher. The last lines show why.
- **For testing:** press **Insert** on the launcher's first page. You can then start at another part of the mission.

## Built-in settings

These apply only to CUSA00640. The launcher always uses these. If you start the emulator yourself, set the variable to choose something else.

| Setting | Value | Meaning |
|---|---|---|
| `SHADPS4_VR` | `1` | PlayStation VR is connected |
| `SHADPS4_OPENXR` | `1` | Look for a real headset; `0` always uses the monitor |
| `SHADPS4_VR_FOLLOW_DISPLAY` | `0` | The simulated headset keeps its own time |
| `SHADPS4_VR_FLAT` | `1` | Without a headset: one ordinary picture on the monitor; `0` shows both eyes |
| `SHADPS4_VR_FLAT_SIZE` | | Size of that picture, such as `1920x1080`. The launcher sets it |
| `SHADPS4_VR_EARLY` | as needed, never without a headset | `1`: the game always begins a frame as soon as it has handed in the one before; `0`: never |
| `SHADPS4_VR_ONE_EYE` | `1` | Without a headset only: the game draws one eye instead of two; `0` draws both |
| `SHADPS4_VR_HEAD_MOVES` | `100` | With a headset only: how much the ship moves your head in the cockpit, in percent of the original, 0 to 100. The launcher sets it |
| `SHADPS4_VR_HEAD_TIPS` | `100` | With a headset only: how far the cockpit tips around you when you pull up or push down, in percent of the original, 100 to 200. The launcher sets it to 125, unless **HEAD MOVEMENT** is **ORIGINAL** |
| `SHADPS4_VR_RECENTER_HINT` | `1` | `0`: the game no longer shows its message to hold OPTIONS when your head leaves the middle of the cockpit. The launcher sets that |
| `SHADPS4_VR_TURN` | `100` | How fast the X-wing can turn and roll, in percent, 100 to 300. The launcher sets it |
| `SHADPS4_VR_FPS` | `60` | Frames a second, 60 to 165. A headset has to refresh as often. The launcher sets it |
| Readbacks | Precise | Used if they are off in the emulator's settings |

## How the launcher works

- `launcher/vr-pieces.txt` lists which parts of the game's large files the mission reads. **BUILD** checks your files, copies only those parts one after another, and keeps the list beside them. The emulator shows them to the game at their old places.
- In its own copy it changes one settings file, `Patch/initfs_Gen4b`: the level the game starts with, the difficulty the mission's menu would set, the picture size, no changing of the size while playing, and how late the world is shown.
- The music and the two menu sounds are made from your built copy the first time they are needed.

The small copy works only with the emulator in this project.

## Building

You need Visual Studio 2022 with the C++ and Clang tools.

```
git clone --recursive https://github.com/DukeHoleman/Star-Wars-Rogue-One-VR-Mission-Launcher
cd Star-Wars-Rogue-One-VR-Mission-Launcher
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DENABLE_OPENXR=ON
cmake --build build --target shadps4
launcher\build.cmd
```

Run these in an *x64 Native Tools Command Prompt*. The launcher is built with the compiler that comes with Windows. It expects the emulator beside it as `app\shadPS4-Rogue_One_VR_Mission.exe`, together with `vr-pieces.txt`, `version.txt` and `LICENSE`.

## With shadPS4 QtLauncher

You can also play without this launcher, from [shadPS4 QtLauncher](https://github.com/shadps4-emu/shadps4-qtlauncher). It still needs the emulator of this project: the official shadPS4 0.21 has neither a picture for a headset nor the desktop mode, and most of the boxes below are switches of this one.

1. In QtLauncher, add `shadPS4-Rogue_One_VR_Mission.exe` as a version and choose it.
2. While QtLauncher is open, run `Install-ShadPS4-QtLauncher-Patches.cmd`. Or do it by hand, see below.
3. Right click Battlefront, choose **Cheats / Patches**, then **Patches**, pick the file, tick what you want and save.

**By hand:** in QtLauncher, choose **File**, **Open shadPS4 Folder**, and drag the whole `Rogue One VR` folder from `patches` in the download into the `patches` folder there. Both files in it are needed:

```
patches\Rogue One VR\Rogue One VR X-Wing Mission.xml
patches\Rogue One VR\files.json
```

For a new version, replace both files and tick your boxes again.

| Patch | |
|---|---|
| Start at the Mission Menu | Starts right at the VR mission's menu. The game's files stay as they are |
| VR Resolution | The picture for each eye in a headset, 960x1080 to 2880x3240 |
| Desktop Resolution | On the monitor, without a headset, 1280x720 to 3840x2160 |
| Frame Rate 72, 80, 90, 120, 144, 165 | Set the headset or monitor to the same number of Hz. Above 90 is for the desktop |
| Roll | See **ROLL** above |
| Roll Speed 105 to 125 | Rolls 5 to 25 percent faster, with **Roll** ticked too |
| Aim Speed 105 to 125 | Turns 5 to 25 percent faster to where you aim |
| No Dead Zone | For gamepads |
| Head Tilt | On the desktop, your head turns a little to where you steer |
| No Head Movement | In a headset, the ship no longer pushes your head around in the cockpit |
| No Recenter Message | The message that asks you to hold OPTIONS stays away |
| Control Delay 0.05, 0.03 | The ship answers sooner. The original has 0.1 seconds |

Tick **Start at the Mission Menu**, and one picture size, frame rate, roll speed and control delay only. To play as with this project's launcher, also tick **No Head Movement**, **No Recenter Message** and **Control Delay 0.05**. With nothing else ticked the mission plays as on the PS4: in a headset, 960x1080 for each eye, 60 frames a second, no rolling, and the gamepad's dead zone. What is ticked counts from the next start of the game.

On the desktop, keyboard and mouse take over when you click in the game. For QtLauncher's **Full Screen** button, press Esc first to free the mouse.

Flight sticks, other keys and other buttons are set in this project's own launcher, under **CONTROLS**. To use them here too, copy `flightstick.ini` from its `user` folder into the one of QtLauncher (**File**, **Open shadPS4 Folder**). For **Roll**, **No Dead Zone** and **Head Tilt** only the boxes count, not that file.

`Patch-GameFile-to-Boot-to-VR-Mission.cmd` of older versions is gone: **Start at the Mission Menu** does the same without changing a file. If you ran it before, the game starts at the mission's menu with or without the box. To undo that, delete `initfs_Gen4b` in the game's `Patch` folder and rename `initfs_Gen4b.original` beside it to `initfs_Gen4b`.

## What was changed

The repository starts from the official tag `v.0.21.0` and keeps its history. On top of it come:

1. **PlayStation VR support**, largely from AstroQuest: headset, tracking, camera and social screen, and the OpenXR host.
2. **The Battlefront mission:** the simulated headset, a fix for black flicker, bounds on copies between pictures of different sizes, keeping the game, the display and the headset in step at the frame rate you choose, 3D sound that plays, and the settings above.
3. **Picture sizes and stability:** the memory the largest sizes need, and a fix for a crash in the options menu.
4. **The launcher**, and what it needs from the emulator: the small copy, closing after the mission, finding the headset, and playing with a flight stick.

Some of the fixes are made for this one game, so they are not meant for the official project. All of the work on this version was done with Claude AI, and tested by playing.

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
