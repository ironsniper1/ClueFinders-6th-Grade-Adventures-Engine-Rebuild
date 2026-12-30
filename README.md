# ClueFinders 6th Grade Adventures: Engine Rebuild

![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)

A from-scratch C rebuild of the engine behind **The ClueFinders 6th Grade Adventures: The Empire of the Plant People** (The Learning Company), so the original game runs on modern 64-bit Windows, with no installer, no compatibility mode, no DirectDraw and no 8-bit display mode.

The engine is new code, written with a full Ghidra decompilation of the original `CF6.EXE` as the reference. It loads the game's own data files unchanged: compiled scripts, resource archives, animations, sounds, bitmap fonts and Smacker movies. The original program is neither used nor needed.

> **The game itself is not included.** This repository contains only the new engine, its test tools and the reverse-engineering tools. You need your own copy of the original CD-ROM to play.

> **There may still be bugs.** The game is playable, but it hasn't been tested from start to finish. If something looks, sounds or acts wrong, please [open an issue](https://github.com/ironsniper1/ClueFinders-6th-Grade-Adventures-Engine-Rebuild/issues/new). [Reporting a bug](#reporting-a-bug) says what to include.

- One 64-bit `CF6.exe`, about 320 KB. No extra DLLs and no third-party libraries.
- A resizable window or borderless full screen, always 4:3, with sharp pixels.
- Story mode and practice mode, all nine puzzles, movies, speech, music and saved players.
- A second build for Linux / WSL that plays the game from a script on a virtual clock and saves pictures, for testing.

---

## Contents

- [Status](#status)
- [Known issues and limits](#known-issues-and-limits)
- [Reporting a bug](#reporting-a-bug)
- [Getting the game running](#getting-the-game-running)
- [Controls](#controls)
- [Command-line options](#command-line-options)
- [Saved players, settings and log](#saved-players-settings-and-log)
- [Building](#building)
- [How it works](#how-it-works)
- [Source guide](#source-guide)
- [Puzzles and places](#puzzles-and-places)
- [Testing with the headless build](#testing-with-the-headless-build)
- [Differences from the original](#differences-from-the-original)
- [Reverse-engineering tools](#reverse-engineering-tools)
- [Troubleshooting](#troubleshooting)
- [Contributing](#contributing)
- [License](#license)
- [Legal](#legal)

---

## Status

The engine is complete enough to play, and is still being compared with the original.

| Area | State |
|---|---|
| Opening movies, sign-in, new and returning players | working |
| Walking between places, clue movies, backpack, video phone, LapTrap, practice menu | working in the test build |
| All nine puzzles | each solved in the test build, most of them at level 1 |
| All four levels | loaded and played with random input in 23 long runs, with no crash or script error |
| Saving and resuming | working |
| The ending movie and "play again" | working in the test build, reached with the game's built-in tester menu |
| Windows program: window, full screen, mouse, keyboard, exit box | tried on Windows 10 |

"Test build" means the [headless build](#testing-with-the-headless-build). It runs the same engine as `CF6.exe`, without a window.

---

## Known issues and limits

Expect some rough edges. These things have **not** been checked yet:

- one complete play-through of the story from start to finish
- every puzzle at every level: most were solved only at level 1
- every animation against the original, so small visual differences are likely
- sound by ear; so far it has only been measured in the test build
- Windows versions other than 10, and playing straight from a real CD
- other editions of the game: this was developed with one that has a 2001 copyright date

Problems that players have already found and that are now fixed include an arm that vanished during an animation, word tiles that didn't crack when landed on, exit arrows that didn't show after a puzzle, and explosions drawn in the wrong place. Similar faults may remain elsewhere, so **reports are very welcome**.

---

## Reporting a bug

Found something wrong? **Please [open an issue](https://github.com/ironsniper1/ClueFinders-6th-Grade-Adventures-Engine-Rebuild/issues/new)**, even if it seems small. Have a look at the [existing issues](https://github.com/ironsniper1/ClueFinders-6th-Grade-Adventures-Engine-Rebuild/issues) first, in case it's already there.

Helpful things to include:

1. **Where it happened:** the puzzle or place ([names are listed here](#puzzles-and-places)), the level, and story or practice mode.
2. **What you did** just before it, step by step.
3. **What happened**, and **what you expected** or what the original game does there.
4. **How often:** every time, or only sometimes.
5. **Your Windows version**, and the release you use (for example 1.0.0), or the date you built the source.
6. **A screenshot**, if it is something you can see.
7. **`CF6.log`**, copied before you start the game again, because each start replaces it. If you can repeat the problem, run it once with more detail:

   ```powershell
   .\CF6.exe --trace
   ```

> **Check the log before you post it.** It contains folder paths from your PC, which can include your Windows user name. Please don't attach the game's own files.

---

## Getting the game running

1. Download the zip from the [latest release](https://github.com/ironsniper1/ClueFinders-6th-Grade-Adventures-Engine-Rebuild/releases/latest) and unzip it, or [build `CF6.exe`](#building) yourself.
2. Give it the game's files, in one of these ways:
   - **A copy of the CD (recommended):** copy the CD's `Data` folder to a folder on your PC and put `CF6.exe` beside it.
   - **The CD or a mounted image:** put it in the drive and run `CF6.exe` from anywhere.
3. Run `CF6.exe`.

A folder set up the first way looks like this:

```
ClueFinders6\
├── CF6.exe
└── Data\
    ├── Movies\       movies (.smk)
    ├── RSC\          art, sounds, fonts, palettes and texts (.rsc)
    └── Scripts\      compiled game scripts (.mps) and puzzle data (.txt)
```

`Data` takes about 330 MB. If you copy the CD's `INSTALL` folder too, the window uses the original game's icon from it.

### Where it looks for the files

The first of these that holds the game wins:

1. the folder given with `--data`
2. the folder `CF6.exe` is in, then up to three folders above it
3. the folder you picked last time (kept in `CF6.ini`)
4. the top level of every local drive, CD drives first
5. a folder you pick in a dialog

Each can be the folder that holds `Data`, or `Data` itself. It counts if it has `Scripts\StartUp.mps`, `Scripts\growth.mps` and `RSC\Com.rsc`, so the other ClueFinders games aren't mistaken for this one.

---

## Controls

| Input | What it does |
|---|---|
| Mouse, left button | everything: click, and drag puzzle pieces |
| Keyboard | type a player's name on the sign-in screen |
| Backspace | erase while typing a name |
| Ctrl+R | remove the selected player on the sign-in screen |
| Space, or a click | skip a movie |
| Esc | ask to leave the game; in some movies it skips instead |
| Alt+Enter or F11 | full screen on or off |
| Shift+Esc | leave full screen |
| The window's X | the game asks first, then saves; during a movie it skips the movie |

In the game:

- Click the **characters** to hear what to do again.
- Click the **red video phone** for hints from Joni and Santiago.
- Click **LapTrap** for the menu: map, reference texts, progress and levels, ClueFinders' Club, settings, credits, sign in and quit.

---

## Command-line options

| Option | What it does |
|---|---|
| `--data <folder>` | the game's `Data` folder, or the folder that holds it |
| `--fullscreen` | start in full screen |
| `--trace` | write every script event to `CF6.log`, for bug reports |
| `--script <NAME.mps>` | for development: start one script without a player; it may stay black |

```powershell
.\CF6.exe --data "D:\Games\ClueFinders6" --fullscreen
```

---

## Saved players, settings and log

| File | What it holds |
|---|---|
| `CF6.dat` | the list of players |
| `user1.dat`, `user2.dat`, ... | one player each: progress, levels, puzzles, backpack |
| `CF6.ini` | the game folder you picked, if you used the dialog |
| `CF6.log` | the last run: folders in use, scenes, errors |
| `CF6 picture 1.bmp`, ... | what the game's print buttons save (see [differences](#differences-from-the-original)) |

They go in the folder `CF6.exe` is in. If that folder can't be written to (Program Files, for example), they go in `%LOCALAPPDATA%\ClueFinders6`.

**To back up or move your players, copy `CF6.dat` and all the `user*.dat` files together.** It's worth doing before you try a new version. The files follow the original's layout, but swapping them with the original program hasn't been tested.

---

## Building

The engine is plain C (`-std=gnu11`) with no third-party libraries. `CF6.exe` is cross-compiled with mingw-w64 GCC and needs only system DLLs. The easiest way on Windows is WSL.

**On Windows, with WSL.** Install WSL once, from an administrator PowerShell, then restart if it asks you to:

```powershell
wsl --install -d Ubuntu
```

**In the Ubuntu window, or on any Debian / Ubuntu Linux:**

```sh
sudo apt update
sudo apt install make mingw-w64
cd /path/to/this/repository/engine      # under WSL, C:\ is /mnt/c
make
```

The result is `engine/build/CF6.exe`. Visual Studio isn't supported.

---

## How it works

Most of the game isn't in the original program: rooms, dialogue and puzzle rules are in compiled scripts (`.mps`), written in the studio's own language. A script creates objects of built-in classes (a character, an animation, a queue of actions), sets their properties, tells them to play something, and waits for their events. The engine supplies those classes and has to behave exactly as the scripts expect.

```
   your game CD                      this project
 ┌───────────────────┐        ┌──────────────────────────────────────────┐
 │ Scripts\*.mps     │ ─────► │ script engine (vm.c, mps.c)              │
 │                   │        │   creates and drives the game's classes  │
 │                   │        │   (natives.c, script/cf6/)               │
 │ RSC\*.rsc         │ ─────► │ resources (ne.c): animations, palettes,  │
 │                   │        │   fonts, sounds, texts                   │
 │ Movies\*.smk      │ ─────► │ Smacker decoder (smk.c, movie.c)         │
 └───────────────────┘        │                                          │
                              │ 640×480 8-bit picture + 22,050 Hz sound  │
                              └────────────────────┬─────────────────────┘
                                                   │ platform.h
                                   ┌───────────────┴───────────────┐
                                   │ plat_win.c        plat_host.c │
                                   │ Windows           tests       │
                                   └───────────────────────────────┘
```

**Startup.** `game.c` starts `StartUp.mps`, which describes the map, plays the opening movies and hands over to the sign-in screen. From there each script names the next (`relay`).

**One frame**, 60 times a second:

1. take the mouse and keyboard input
2. run the script until it waits, up to 20,000 instructions
3. hand clicks and keys to the object under the pointer or the open dialog
4. move on characters, actions, puzzles, animations and movies
5. run the scripts' event handlers
6. change scene if a script asked for it
7. mix the sound, redraw what changed, add the cursor, show the picture

### The game's file types

| Type | Contents |
|---|---|
| `.mps` | a compiled script: instructions, words, a table of names |
| `.rsc` | a 16-bit Windows (NE) resource file with `ASEQ` animations, `RRGB` palettes, `WAVE` sounds, `NFNT` fonts, texts and puzzle data |
| `.smk` | a Smacker movie: 8-bit pictures with palette changes and sound |
| `*Data*.txt` | data for two of the puzzles, as plain text |

---

## Source guide

About 11,700 lines, in `engine/src/`. Names in square brackets in comments, such as `[stepSequence]`, are functions of the original as named in `decompile/names`.

| File | What it does |
|---|---|
| `game.c` | the main loop and scene changes |
| **`script/`** | |
| `mps.c` | loads compiled scripts |
| `vm.c` | the script engine: variables, expressions, procedures, events, objects |
| `natives.c` | puts the parts in `cf6/` together |
| **`script/cf6/`** | **the classes and commands the scripts use** |
| `core.c` | what every class shares: the scene, the archives, events, common properties |
| `animation.c` | `RAnimation`, `OMAnimation`, `RHotSpot`, `RPButton` |
| `group.c` | `RMultiTrinket`, `RCharacter`, `RList` |
| `actions.c` | `RQueue`, `RCompositeAction`, `RRandomAction` and the actions they hold |
| `text.c`, `dialog.c` | `RText`, `RTextID`, `RVText`; dialog boxes and selection lists |
| `sound.c` | music, sound effects, `RSmackerMovie`, the scene's picture |
| `input.c` | the pointer, the keys, `REvent`, timers, the cursor |
| `dataset.c` | `RDatasetBank`: which puzzle comes next |
| `ledger.c` | saved players, the map and progress: `RDatFile`, `WorldPort`, `RLedger` |
| `puzzles.c` | the puzzles' own classes, and the paths things fly along |
| `frame.c` | the remaining commands, and what the main loop calls |
| **`engine/`** | |
| `trinket.c` | things on the screen: order, drawing, changed areas, which one is under the pointer |
| `anim.c` | playing animations |
| `nfnt.c` | the game's bitmap fonts |
| `mixer.c`, `soundbank.c` | the sound mixer; loading and keeping sounds |
| `movie.c` | playing movies in step with their sound |
| **`rsc/`** | |
| `ne.c`, `aseq.c`, `wave.c`, `smk.c` | `.rsc` archives, animation data, sounds, the Smacker decoder |
| `files.c` | opens files whatever their upper and lower case |
| **`platform/`** | |
| `platform.h` | the only interface to the system: picture, input, time, sound, files |
| `win32/plat_win.c` | Windows: window, drawing, mouse and keys, sound, finding the game; the program's `main` |
| `host/plat_host.c` | the test platform: virtual clock, scripted input, pictures as BMP |

---

## Puzzles and places

| Script | Puzzle | What you do |
|---|---|---|
| `door` | Mysterious Locks | reading, geography, biology: line up the right answers to open the lock |
| `Steps` | Steps of Expression | vocabulary and grammar: complete the text with word blocks |
| `cliffs` | Perilous Faults | spelling: find the word hidden in the cliff face |
| `KO` | Recipe for Disaster | decimals and fractions: mix the exact potion for the guard plants |
| `NEST` | Cave of Danger | arithmetic: shoot the spores with the right answers |
| `bridge` | Chasm of Time | history: put events in order |
| `epa` | Pollution Detectives | research and logic: find out who pollutes the water |
| `growth` | Bacterial Growth | logic: work out the settings of the Bacteri-O-Matic |
| `Plant` | Pollution Solution | logic: arrange bacteria to clean the water |

| Script | Scene |
|---|---|
| `StartUp`, `signin` | the map's description and opening movies; the sign-in screen |
| `Clue1` to `Clue4` | places with characters and clues |
| `main` | picks the next place on the map and plays the walking movies between them |

---

## Testing with the headless build

`hostrun` runs the same engine with no window, and with AddressSanitizer and UndefinedBehaviorSanitizer on. Time is virtual, so the same input always gives the same pictures. It needs `gcc`, `make` and your copy of `Data`.

```sh
cd engine/tools
make -f Makefile.host hostrun
CF6_DATA=/path/to/Data CF6_SAVE_DIR=. CF6_SEED=1 CF6_STATE=41:1:1 CF6_SHOTS=30000 CF6_END=31000 ./hostrun
```

That opens Steps of Expression at level 1 in practice mode and writes `shot_30000.bmp` in the current folder. The log goes to the screen.

| Variable | What it does |
|---|---|
| `CF6_DATA=folder` | the game's `Data` folder |
| `CF6_STATE=place:level:practice` | start at a place on the map; the numbers are the `MapState` lines of the decompiled `StartUp.mps` |
| `CF6_END=ms` | leave the game at this time (default 30000) |
| `CF6_SHOTS=ms,ms,...` | save pictures at these times |
| `CF6_CLICKS=ms:x:y,...` | click |
| `CF6_DRAGS=ms:x1:y1:x2:y2,...` | drag from one point to another in half a second |
| `CF6_KEYS=ms:code,...` | press a key by its character code: 32 Space, 13 Enter, 8 Backspace, 27 Esc, 18 Ctrl+R |
| `CF6_SEED=n` | start the random numbers here |
| `CF6_SAVE_DIR=folder` | the folder for saved players |
| `CF6_SPY=ms,...` | list what is on the screen at these times; `CF6_VARS=a,b.*` adds script variables |
| `CF6_CALL=ms:procedure,...` | run a procedure of the script |
| `CF6_TRACE=1` | log every script event |
| `CF6_OVERLAP=1` | list pictures that cover each other |
| `CF6_WAV=1` | write the mixed sound to `sound.raw` |

### Other test tools

| Tool | What it does |
|---|---|
| `runs.py` | runs several `hostrun` cases at once and puts their screenshots in one picture; it expects `Data` in the folder that holds `engine` |
| `mpsrun.c` | runs one script with every class stubbed, to see what it asks for |
| `aseqdump.c` | prints the steps of an animation |
| `smkcheck.c` | checksums of each movie frame, and the sound |
| `dat.py` | lists what is in a saved player's file |
| `sheet.py` | puts BMPs side by side in one PNG |
| `ref.py` | prints functions from a decompile with the noise taken out |

Don't commit the pictures: they show the game's art.

---

## Differences from the original

The goal is to match the original, odd behaviour included. These differences are known:

- **Printing.** The game's print buttons save a picture (`CF6 picture 1.bmp` and so on) in the players' folder instead of using a printer.
- **Display.** The game runs in a window or borderless full screen instead of switching the monitor to 256 colours.
- **Random numbers** come from another generator, so the same start doesn't give the same puzzles as the original.
- **The separate assessment program** ("test drive") on the CD isn't part of this rebuild.

If you notice any other difference, it is probably a bug: please [report it](#reporting-a-bug).

---

## Reverse-engineering tools

`decompile/` holds what was used to take the original apart with [Ghidra](https://ghidra-sre.org/) 12.2. Every function found has a name, but most names were **worked out**, not recovered, so expect some wrong ones.

| Folder | Contents |
|---|---|
| `tools/` | a C# program (.NET 10) that unpacks `.rsc` archives, decompiles `.mps` scripts and works out names |
| `ghidra-scripts/` | Java scripts that apply names and types in Ghidra and export the result |
| `names/`, `lists/` | names, types and corrections for the original's functions and data, by address |
| `scripts/` | PowerShell helpers that run the passes |

**The decompiled output is not included**, because it is derived from the original program, and neither are the game's files.

These are the working tools, kept for reference rather than as a finished pipeline. The helper scripts take a work folder as their first argument and need these environment variables:

| Variable | Folder |
|---|---|
| `CF6_GAME` | your copy of the original game |
| `GHIDRA_HOME` | Ghidra 12.2 |
| `JAVA_HOME` | the JDK that Ghidra uses |

---

## Troubleshooting

| Problem | What to try |
|---|---|
| "The game's files weren't found" | Check that `Data` holds `Movies`, `RSC` and `Scripts`, then put `CF6.exe` beside `Data` or use `--data`. |
| "That folder doesn't hold the game" | Pick the folder that contains `Data`, or `Data` itself. |
| Windows warns about an unknown program | New, unsigned programs often set this off. Check the zip's SHA-256 against the one on the release page, or build it from this source yourself, so you know what is in it. |
| No sound | Check that Windows has a working output device, then restart the game. Without one the game runs silently. |
| Your players are missing | Look for `CF6.dat` both beside `CF6.exe` and in `%LOCALAPPDATA%\ClueFinders6`. The first lines of `CF6.log` say which folder is used. |
| Nothing happens when it is started a second time | Only one copy runs at a time; the running one comes to the front. |
| The game is stuck in a puzzle or scene | Close the window and choose to exit, which saves, then start again. Please [report it](#reporting-a-bug) too. |
| Something looks or acts wrong | Run with `--trace`, repeat it, and [open an issue](https://github.com/ironsniper1/ClueFinders-6th-Grade-Adventures-Engine-Rebuild/issues/new). |

---

## Contributing

Bug reports, comparisons with the original game and fixes are all welcome.

- **Match the original.** If the original does something odd, so should this engine. Explain any deliberate difference in a comment.
- **Keep the system out of the engine.** Anything specific to Windows belongs in `plat_win.c`, behind `platform.h`. Some comments mention a PlayStation 2: parts of the engine were first written for one, and that layer isn't in this repository.
- **Never commit the game's files**, or anything made from them, such as pictures. `.gitignore` blocks the usual ones.

---

## License

The source and tools in this repository are licensed under the **GNU General Public License v3.0** (see [`LICENSE`](LICENSE)). You may use, study, change and share them, as long as any distributed changes are also released under GPL-3.0 with their source.

The license covers only the code in this repository, not the original game or its files.

## Legal

This is an independent, non-commercial preservation project. It is not affiliated with or endorsed by The Learning Company or any current rights holder. "The ClueFinders" is a trademark of its respective owner.

No original game data, art, audio, video or program files are distributed here. The engine is new code that reads the original files, which you must supply from a copy you own.
