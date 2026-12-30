# ClueFinders 6th Grade Adventures: Engine Rebuild

![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)

A from-scratch C rebuild of the engine behind **The ClueFinders 6th Grade Adventures** (The Learning Company), so the original game runs on modern 64-bit Windows, with no installer, no compatibility mode, no DirectDraw and no 8-bit display mode.

The engine is new code, written with a full Ghidra decompilation of the original `CF6.EXE` as the reference. It loads the game's own data unchanged: compiled scripts, resource archives, animations, sounds, bitmap fonts and Smacker movies.

> **The game itself is not included.** This repository contains only the new engine, its test tools and the reverse-engineering tools. You need your own copy of the original CD-ROM to play.

## Status

The engine is complete enough to play, and is still being compared with the original. Expect small visual differences.

| Area | State |
|---|---|
| All nine puzzles | each solved in the test build, most of them at level 1 |
| All four levels | loaded and played with random input in 23 long runs, with no crash or script error |
| Walking between places, clue movies, backpack, radio, LapTrap, practice menu | working in the test build |
| Saving and resuming, the ending movie and "play again" | working; the ending was reached with the game's built-in tester menu |
| Windows program: movies, sign-in, first puzzles, resuming, the exit box, full screen | tried on Windows 10 |

Not checked yet: sound by ear, printing, and one complete play-through of the story from start to finish.

## Playing

1. Copy the `Data` folder from your CD-ROM to a folder on your PC.
2. Build `CF6.exe` (below) and put it in the folder that holds `Data`.
3. Start it. It looks for `Data` beside itself and in the folders above, then on CD drives, then asks.

| | |
|---|---|
| Alt+Enter or F11 | full screen on and off |
| Closing the window | the game asks first, then saves; during a movie it skips the movie |
| Saved players | `CF6.dat` and `user*.dat` beside the program, or `%LOCALAPPDATA%\ClueFinders6` if that can't be written |
| `CF6.log` | what the last run did, in the same folder |

Options: `--data <folder>`, `--fullscreen`, `--trace` (log each script event), `--script NAME.mps` (developers: start one script without a player; it may stay black).

## Building

The engine is plain C with no third-party libraries. On Linux or WSL (Ubuntu):

```sh
sudo apt install make mingw-w64
cd engine
make            # build/CF6.exe
```

## Source guide

| Folder | Contents |
|---|---|
| `engine/src/game.c` | main loop |
| `engine/src/script/` | the script virtual machine (`vm.c`, `mps.c`) |
| `engine/src/script/cf6/` | the classes the scripts use: animations, sound, text, dialogs, puzzles, saved games |
| `engine/src/engine/`, `engine/src/rsc/` | drawing, movies, sound mixing, archive formats |
| `engine/src/platform/win32/` | window, input, sound output |
| `engine/src/platform/host/` | test platform without a window |
| `engine/tools/` | the test build and its helpers |
| `decompile/tools/` | C# extractor, script decompiler and naming tool (.NET 10) |
| `decompile/ghidra-scripts/` | Ghidra scripts that apply names and types and export the result |
| `decompile/names/`, `decompile/lists/` | names and types worked out for the original's functions and data, by address |
| `decompile/scripts/` | PowerShell helpers that run the passes |

Names in square brackets in comments, such as `[stepSequence]`, are functions of the original as named in `decompile/names`.

## Testing

`hostrun` is the same engine with memory checking, virtual time and scripted input. It needs `gcc` and `python3`, and `Data` in the folder that holds `engine`.

```sh
cd engine/tools
make -f Makefile.host hostrun
CLEAN=1 python3 runs.py OUTDIR "steps||CF6_STATE=41:1:1 CF6_SHOTS=30000 CF6_END=31000"
```

`CF6_STATE=place:level:practice` starts at a place on the map. `CF6_CLICKS`, `CF6_DRAGS` and `CF6_KEYS` give input, `CF6_SHOTS` takes pictures, `CF6_SPY` lists the objects on screen, `CF6_CALL` runs script procedures and `CF6_WAV=1` records the sound. See `hostrun.c` and `plat_host.c`.

## Reverse-engineering tools

These are the working tools, kept for reference rather than as a finished pipeline. They take a work folder as their first argument. Set these first:

| Variable | Folder |
|---|---|
| `CF6_GAME` | your copy of the original game |
| `GHIDRA_HOME` | Ghidra 12.2 |
| `JAVA_HOME` | the JDK that Ghidra uses |

The decompiler's output is not in this repository, because it is derived from the original program.

## Contributing

- **Match the original.** If the original does something odd, so should this engine. Explain any deliberate difference in a comment.
- **Never commit the game's files**, or anything made from them, such as pictures. `.gitignore` blocks the usual ones.
- `CF6.log` contains folder paths from your PC, which can include your Windows user name. Check it before posting.

## License

The source and tools in this repository are licensed under the **GNU General Public License v3.0** (see [`LICENSE`](LICENSE)). The license covers only the code in this repository, not the original game or its files.

## Legal

This is an independent, non-commercial preservation project. It is not affiliated with or endorsed by The Learning Company or any current rights holder. "The ClueFinders" is a trademark of its respective owner.

No original game data, art, audio, video or program files are distributed here. The engine reads the original files, which you must supply from a copy you own.
