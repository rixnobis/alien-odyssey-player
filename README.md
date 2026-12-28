# Alien Odyssey player

An open-source player for *Alien Odyssey* (Argonaut Software / Philips Interactive Media, 1995), the DOS CD-ROM game.
It reads the files of your own copy and runs them on a modern machine: no DOS, no emulator. The rules are read out of
the original programs.

No game files are included, and none will be. You need the CD.

## What works

The whole game, from the logos to the end:

| Part | |
| --- | --- |
| Logos, title of the 3D library, opening film | yes |
| Forest: the chase on hover bikes | yes |
| First village | yes |
| Comms bunker, on foot | yes |
| Second village | yes |
| Mine: the ride through the tunnels | yes |
| Armoury, on foot | yes |
| Menu and credits | yes, without the pages for joysticks and keys |
| Saved games | yes, in the parts on foot, as in the original; the files work in both directions |

The forest and the mine were compared with the original programs, given the same input and the same random numbers, over
whole rides on both difficulties. The forest is the same in every picture and every sound. So is the mine, except that
the original's sight leaves a few points standing at the lower edge of the window, which are cleared here.

The parts on foot were compared room by room: every room of both levels with everything in it, on both difficulties, with
random keys, 210 runs and 132 000 pictures. The game went the same way in all of them. Of the pictures 13 are not the
same, each by one point, not counting a place that lies in the dark: there the original shows left-over pieces of the
last room and this player shows black. Terminals, doors with a tune, the truck ride and saved games were compared too.

Both levels were also played from beginning to end, on both difficulties, by a program that presses the keys (`--auto --foot`)
and cannot be hurt. The original, given the same keys, went the same way to the same end each time. In the comms bunker every
picture is the same; in the armoury 29 of 46 664 are not, each by one to three points.

The opening with its animated title, the credits, the menu and both villages were compared as well, and are the same picture
for picture and in the sound of their films. In the menu a mouse points at the rows here; the original only steps with it.

Text and subtitles come in the six languages of the disc: English, Dutch, German, French, Spanish and Italian.

## Download

Windows and Linux (x86-64) builds are on the
[Releases page](https://github.com/rixnobis/alien-odyssey-player/releases). There is nothing to install.

## Getting the game files

Start the player and show it the disc once: an image (`.iso`, or `.cue` with its `.bin`), or a folder with the contents
of the disc. *Play the game* then starts from the beginning. `--help` lists what can be started from the command line.

## Playing

| Input | Action |
| --- | --- |
| Mouse, or arrow keys | aim; choose in the menu |
| Left button, Space or Ctrl | fire; also skips a film |
| Right button, or left Shift | shield |
| A and D, or N and M | in the mine, roll to the left and to the right |
| Esc | leave |
| P | pause |
| F11, Alt+Enter | full screen |

In the forest you follow a friend: do not shoot him. The enemy's grenades can be shot in flight, and the shield stops
them. A gun that is too hot fires more slowly. The screens on the bike show how the friend is doing (left), your shield,
damage and heat (middle), and the way to the village (right).

In the mine the way is fixed. Roll so that the craft lies level with the bars and gates it passes; on *Normal* two marks
in the middle turn from red to green when it fits. Shoot the ships and what they send. The shield stops missiles and
mines, but not walls.

The *Sound* menu picks what the music plays on: the FM chip of a Sound Blaster with the game's own instruments, or any
SoundFont (`.sf2`) you have. The *System* menu has the original's 4:3 picture or square pixels, the game in a window of
its own, and a debug window.

On foot the keys are the original's:

| Key | Action |
| --- | --- |
| Up, Down | walk forwards and backwards |
| Left, Right | turn |
| left Shift | run, with the arrows |
| Alt | step aside instead of turning; with Shift as well, roll |
| Z | crouch; also to pick something up |
| X | jump |
| 1 | draw the gun, or put it away |
| Ctrl | fire |
| Space | act: terminals, lifts, switches |
| A | audio key, once you have it |
| Esc | menu, with the saved games |

At a terminal the mouse or the arrows move the pointer, and the left button or Space presses. On the truck you shoot with
the left button or Ctrl. Some doors hum a tune: play it on the audio key, with the arrows and Space.

Saved games are in the folder `savegame` beside the player's settings (`~/.local/share/rixnobis/alien-odyssey-player` on Linux,
`%APPDATA%\rixnobis\alien-odyssey-player` on Windows), as `GAME00.SCT` to `GAME07.SCT`, and can be copied from and to the
original's folder.

## Building

Clone with the submodules: `git clone --recursive https://github.com/rixnobis/alien-odyssey-player`

**Linux**: a C++23 compiler, `make`, `pkg-config` and SDL 3.
```
make
```
If your distribution has no SDL 3 package, build the bundled copy first:
```
make sdl
make
```

**Windows**: open `vsprojects/alien-odyssey.slnx` in Visual Studio 2026 and build.

clangd works without setting anything up once the submodules are there: `compile_flags.txt` has the flags.

## Licence

MIT, see [LICENSE](LICENSE). SDL, Dear ImGui, [Nuked-OPL3](https://github.com/nukeykt/Nuked-OPL3) and
[TinySoundFont](https://github.com/schellingb/TinySoundFont) are submodules with their own licences. Nuked-OPL3, which
makes the Sound Blaster's music, is LGPL 2.1. The models of the parts on foot are drawn the way
[BRender](https://github.com/foone/BRender-v1.1.2) does it, after its published source, which is
[MIT](third_party/BRender/LICENSE) too.
*Alien Odyssey* belongs to its owners; this project is not connected to them.
