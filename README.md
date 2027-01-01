# BlockPit

A neon 3D block puzzle for the PS5, made with Unreal Engine 5.8. Look down into a pit, turn the falling pieces, fill a layer and it bursts.

It exists as a demo: a small but complete example of a homebrew Unreal Engine app running on a jailbroken PS5, with graphics, controller, rumble, sound and saved scores.

![BlockPit being played](docs/play.jpg)

Tested on firmware 14.23 only.

## Download

Get the zip from the [releases page](https://github.com/pibblesdev/BlockPit/releases). You need kstuff and an app loader such as ShadowMountPlus, both supporting your firmware.

1. Unpack the zip and copy the whole `PPSA99590` folder to `/data/homebrew/` on the PS5.
2. Let ShadowMountPlus find it, then open BlockPit from the home screen.

More help is in `INSTALL.txt` in the zip.

## Modes

Left / right on the title screen. Each keeps its own best score.

| Mode | Pieces |
|---|---|
| Flat | Five classics of four cubes: L, T, S, square, straight |
| Piet Hein | The seven pieces of his Soma cube, three of them not flat |
| Annoying | Grown at random from three to five cubes, 39 shapes in all |

## Controls

| Button | Does |
|---|---|
| D-pad / left stick | Move |
| Square / Circle | Tip left / right |
| Triangle | Tip away |
| L1 / R1 | Spin |
| Cross | Drop |
| Right stick | Look around |
| L2 / R2 | Zoom out / in |
| Options | Pause (L1 / R1 there change the music) |
| Circle, twice | Quit, from the title or pause screen |

## Building

Only needed if you want to change it, or to make your own Unreal game for the PS5.

**Starting from nothing?** [This guide](https://github.com/pibblesdev/UnrealProspero/blob/ps5-14.23/setup/README.md) sets up the whole environment on Windows with WSL, by hand or by letting Claude Code do it, and ends with building BlockPit.

In short, you need:

- Unreal Engine 5.8.0 source, from Epic
- UnrealProspero, [branch `ps5-14.23`](https://github.com/pibblesdev/UnrealProspero/tree/ps5-14.23): [the original](https://github.com/boykopovar/UnrealProspero) plus the fixes BlockPit needs. `port/unrealprospero-14.23.patch` has the same fixes for commit `f152740`.
- [AnyDevKit](https://github.com/boykopovar/AnyDevKit) v0.1.8

Set `deps` in `Build/UnrealProspero/adk.json` to your AnyDevKit dependencies, then:

    Build.bat BlockPit AdkPS5 Shipping -Project=BlockPit.uproject
    RunUAT.bat BuildCookRun -project=BlockPit.uproject -platform=AdkPS5 -clientconfig=Shipping -skipbuild -nocompile -nocompileuat -cook -stage -pak -skipiostore -package "-cmdline=-dpcvars=g.TimeoutForBlockOnRenderFence=15000"

That is the release build, 225 MB. Use `Development` in both lines for a test build with Unreal's log (351 MB).

Optional, after packaging: `scene/dds.sh` turns the pictures in `Build/HomeScreen` into `pic0.dds`, `pic1.dds` and `pic2.dds` for `sce_sys`. The release also uses the `param.json` from that folder.

### Why build Unreal from source?

For most platforms you can download a ready-made editor from Epic's launcher. That won't do here: UnrealProspero adds a new platform to Unreal, and parts of it have to be compiled into the editor and the engine. So you compile the Windows editor once, then the engine for the PS5 once. After that only changed files are compiled again, and a change to the game takes minutes.

### How long it takes

On a 2018 laptop (Intel i7-8850H, 6 cores, 12 threads, 32 GB RAM), 6 files at a time:

| Step | Steps to compile | Time | How often |
|---|---|---|---|
| Unreal editor for Windows | about 3,900 | about 3¼ hours (estimate) | once |
| UnrealProspero and its libraries | 217 | 25 minutes | once |
| Unreal's engine for the PS5, test build with all plugins | 886 | 36 minutes | once |
| The same, release build without unused plugins | 587 | 21 minutes | once |
| The game, after a change to its code | a few | under a minute | every change |
| Convert and package | | 1 to 6 minutes | every change |

The editor's time is an estimate because we slowed and paused that build when the laptop got too warm. It took 5¼ hours in all, and the estimate is worked out from the stretches that ran at full speed. A newer desktop should be a good deal faster.

## What is where

- `Source/BlockPit/Rules.h`: the game rules, plain C++
- `Source/BlockPit/Synth.h`: music player and generated sound effects, plain C++
- `Source/BlockPit/PitView.cpp`: everything you see, and the controller
- `scene/neon.py`: builds the whole scene from code
- `tests/`: `rules.sh` and `sound.sh` test the rules and the sound on Linux, without a PS5 or Unreal

## Credits and licences

The code is under the [MIT License](LICENSE). Music and fonts keep their own licences:

- "Chillwave Nightdrive" by [Bogart VGM](https://opengameart.org/content/chillwave-nightdrive), [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/), loudness evened out
- "Cold Night" by [Kim Lightyear](https://opengameart.org/content/cold-night), [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/), loudness evened out
- "Calm Relax 1" by [The Cynic Project](https://opengameart.org/content/calm-relax-1-synthwave-421k), CC0
- Fonts Monoton (Vernon Adams) and Tilt Neon (The Tilt Project Authors), SIL Open Font License, texts in `Content/Raw`
- `dr_mp3` by David Reid, public domain or MIT-0
- UnrealProspero (the patch), MIT, by boykopovar

Written with the help of Claude Code.

Not affiliated with or endorsed by Sony Interactive Entertainment or Epic Games.

BlockPit uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere.

Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.
