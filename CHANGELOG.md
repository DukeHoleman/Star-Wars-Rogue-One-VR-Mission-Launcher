# What is new

## 1.3.2

- 144 and 165 frames a second on the desktop, in the launcher and in the patch file for QtLauncher. That takes a very fast processor and graphics card: if it does not keep up, a steady 120 looks better.
- **PC OPTIONS** in the pause menu: the launcher's options in the game itself, on pages of their own for controls, gameplay, video and VR. Almost everything changes at once, also the frame rate and the size of the window on the desktop. The resolution in a headset and the control delay change the next time you start the game. What you choose there is kept for the launcher too.
- **AIM SPEED**: a slider that lets the X-wing turn up to 25 percent faster to where you aim. Rolling has its own. Also in PC OPTIONS under GAMEPLAY, and as **Aim Speed** 105 to 125 in the patch file for QtLauncher.
- **Roll Stick** and **Invert Roll** in PC OPTIONS under GAMEPLAY: whether the left or the right thumbstick rolls, and which way around. The picture of the controller in the pause menu changes with it.
- In a headset the frame rate can be **AUTO**: as many frames as your headset shows. New installs start with it.

## 1.3.1

- **ROLL SPEED** replaces **TURN SPEED**: a slider, from normal to 25 percent faster. It only makes the X-wing roll faster. How it turns when you aim is as in the original again.
- For those who play from shadPS4 QtLauncher: the patch file has the options of 1.3 too. **No Head Movement**, **No Recenter Message**, **Roll Speed** 105 to 125, and **Control Delay** 0.05 and 0.03. It needs the emulator of this version.
- The boxes have shorter names, such as **VR Resolution (1920x2160)** and **Desktop Resolution (1920x1080)**. A patch file of an older version still works.
- Fixed: from QtLauncher, **Frame Rate** 72, 80, 90 and 120 did nothing, and it stayed at 60.
- From QtLauncher, only the boxes count for **Roll**, **No Dead Zone** and **Head Tilt**. A `flightstick.ini` copied there kept them on before.
- `Patch-GameFile-to-Boot-to-VR-Mission` is gone: **Start at the Mission Menu** in the patch file does the same without changing a file of the game.
- `Install-Resolution-Patches` is called `Install-ShadPS4-QtLauncher-Patches` now: it adds all the boxes, not only the picture sizes.

## 1.3

### New: three more options

- **CONTROL DELAY:** the game shows its world 0.1 seconds late, and your steering feels that much slower. It is 0.05 seconds now, and can be 0.03, or the original 0.1.
- **TURN SPEED:** let the X-wing turn and roll 10 or 25 percent faster than in the original. It stays at the original speed unless you change it.
- **HEAD MOVEMENT**: in a headset, the ship pushes your head around in the cockpit, sometimes through the roof. That is off now, unless you want the original. Instead, the cockpit tips a little further around you when you pull up or push down.
- **ORIGINAL** sets all three back as well, so the mission plays as on the PS4.

### New: everything in QtLauncher

- For those who play from shadPS4 QtLauncher: the patch file now starts the game right at the mission's menu without changing any of its files, and has the desktop mode with six sizes, 72, 80, 90 and 120 frames a second, rolling, no dead zone and head tilt, besides the sizes for a headset. With nothing ticked the mission plays as on the PS4. It needs the emulator of this version.

### Changed

- Smoother in busy scenes in a headset: where a frame needs the time, the game begins it as soon as it has handed in the one before, instead of waiting for the graphics card.
- A flight stick or gamepad may be connected while the launcher or the game is already running, and the first player stays when his gamepad is unplugged.
- Much less work on the desktop: the game drew the picture for both eyes and showed one. Now it draws one.
- The message that asks you to hold OPTIONS to recenter no longer comes up while you look around. Holding OPTIONS still works.
- The pause menu's picture of the gamepad says what each stick does the way you set it under **CONTROLS**, and shows the targeting computer and Auto Level too.
- On the desktop, your head tips much less when you steer up or down, and small moves to the side hardly turn it.
- In a headset, the picture size 2400x2700 is no longer experimental.
- Other keys at first: Free Look is Space, Boost is Left Shift, and Missile is the middle mouse button. Keys that you saved before stay as they are; **DEFAULT KEYS** under **CONTROLS** gives you the new ones.

## 1.2

**Play it without a headset.** Choose **DESKTOP** in the launcher and the mission runs as an ordinary 16:9 game on your monitor, with a gamepad, a flight stick, or keyboard and mouse.

### New: desktop mode

- One full 16:9 picture, without the round edges a headset has. Sizes from 1280x720 to 3840x2160; the two largest are experimental. **FULLSCREEN** starts it without a window, and F11 switches while you play.
- In the hangar you look around with the sticks or the mouse. After each choice, and after the pause menu, you face the front again.
- With a gamepad or a flight stick, left and right on the D-pad or the hat turn you to the next thing you can choose.
- In flight your head turns and tips a little with the stick, so you see where you are going. **HEAD TILT**, under **OPTIONS**, switches that off. `user\desktop.ini` sets how much, and how wide you see.

### New: keyboard and mouse

- Aim with the mouse, and change every key under **CONTROLS**. Hold C to look around freely while you fly.
- In the hangar and in both pause menus you point at things by looking: the left mouse button selects, the right one goes back. In the pause menus the mouse wheel goes from one option to the next as well.
- Whichever you used last plays: keyboard and mouse, gamepad or flight stick.
- They work in a headset too, once you choose them under **CONTROLS**. You look with your own head, in the pause menu too, and the mouse steers.

### New: a button for the targeting computer

- D-pad up, up on the hat, or R on the keyboard brings up the targeting computer in the cockpit, and puts it away again. You no longer have to look at its button. **CONTROLS** changes which button it is. It works in a headset too.

### New: more frames a second

- Choose 60, 72, 80 or 90 FPS in a headset, and 60, 90 or 120 on the desktop. The original runs at 60. Set your headset to the same number of Hz.
- The mission keeps its speed and its timing. In the busiest battle, even a fast PC drops below 90 at times.

### Fixed: the crackling

- The sound no longer crackles in the big battle. It was not the battle: two clocks drifted apart, and every 5 minutes and 40 seconds the game's sound had to wait for too long.

### Better in a headset

- The monitor shows one 16:9 picture of what you see instead of both eyes. It takes nothing away from the headset. F8 shows both eyes.
- The reticle in the hangar no longer trembles when you move your head.

### Better in the launcher

- A new **OPTIONS** page, which says what each thing on it does. **CONTROLS**, **ROLL**, **NO DEAD ZONE** and **SET UP** are there now, and so are the credits.
- **ORIGINAL**, on the same page, makes the mission play as on the PS4 in one press: no rolling, the gamepad's dead zone, no head tilt, and the ship comes back to level by itself.
- Choose the size of the launcher's window under **OPTIONS**.
- A box to switch the music on and off.
- The sounds of its buttons are much quieter.

### Changed

- **Auto Level** now comes on after holding its button for 1 second instead of 1.5.
- Rolling is quicker, and goes by how far the stick is over.

### Coming from 1.1

- The launcher has a new name, **Star Wars Rogue One VR Mission Launcher**, so 1.1 does not find it by itself. Unzip it and copy what is in the new folder over your old one. Your built game, settings and saves stay.

## 1.1

**The big one: Rogue One VR now has its own launcher.** No QtLauncher, no patching by hand. Choose your files once, press **BUILD**, then **PLAY**.

### New: the launcher

- Builds a small copy with only what the mission needs: about 9 GB instead of more than 40. Your own files are only read, never changed.
- Everything stays in one folder that you can move anywhere.
- Shows whether your VR headset is found, and which one it is.
- Eight picture sizes, up to 2880x3240 for each eye.
- Choose your own player name.
- The game starts at the VR mission's menu, and leaving the mission closes it.
- Looks for new versions and installs them when you say so. Your built game, settings and saves stay.
- Styled after the game's own menu. The music, sounds and artwork come from your own copy of the game: none of it is in the download.

### New: flight stick support

- Made for the Thrustmaster **T.Flight Hotas 4**, with a ready profile: *Default (T.Flight Hotas 4)*. Other sticks that Windows shows as a joystick may work too, starting from the *Standard* profile.
- The throttle sets Energy Distribution directly: it is always where your throttle is.
- No dead zone: the stick works from its middle.
- Give every control the job you want, reverse any axis, and save your own profiles.
- Flight stick and gamepad can both stay connected. Whichever you used last plays, and it switches while you fly.

### New: roll the X-wing

- The original mission has an input for rolling that it never uses. Switch **ROLL** on under **CONTROLS** and it works: left stick sideways on a gamepad, or twist the flight stick.
- With it on, the ship no longer levels itself: it stays as you leave it.
- **Auto Level:** hold R3 (button 10 on the T.Flight Hotas 4) for 1.5 seconds and the ship levels itself again. Press it once, or roll further than 45 degrees, and it is off. You can choose another button.
- It is off at first, so you can play the mission the way it was made. Rolling in VR can make you feel sick.

### New: choose your gamepad's sticks

- Say which stick does what under **CONTROLS**, reverse any of them, and save your own profiles.
- Two profiles are ready: *Default*, and *Alternate*, which aims left and right with the left stick and rolls with the right one.

### New: no dead zone for gamepads

- The game ignores the first 22% of the sticks. **NO DEAD ZONE** under **CONTROLS** makes them work from the middle. It is off at first.

### 3D sound that works

- Sounds come from their side of your ship: left, right, ahead or behind. Before, everything came from the middle.
- Voices and passing ships no longer go silent halfway.
- Less crackling when a lot happens at once: the loudest moments are turned down smoothly, and the sound keeps more in reserve on a PC that needs it.

### Coming from 1.0

- Unzip 1.1 into a new folder and press **BUILD** there. You no longer need QtLauncher, `Patch-GameFile-to-Boot-to-VR-Mission` or `Install-Resolution-Patches`.

### Known problems

- The sound can crackle for a few seconds in one of the busiest fights.
- Sounds keep to their side of the ship: they do not follow your head yet when you look around.
- Sounds above and below you are not told apart from those at your height.
- The headset is kept in step with the game only near 60 Hz. Set yours to 60 Hz if it can do that.
- Tested on one PC: Ryzen 9 5900X, RTX 3080 Ti, Samsung Odyssey+ and Meta Quest 2.

## 1.0

The first version: the whole mission playable in a VR headset, as a custom version for shadPS4 QtLauncher.
