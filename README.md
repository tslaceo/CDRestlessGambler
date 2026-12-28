# Restless Gambler

A gambling helper for **Crimson Desert**. On your turn at a table of Duo, Five-Card or Banker's Dice it lights up the
move it thinks best and shows your chance to win the pot. When an opponent cheats, it lights up Accuse. And if you want,
it plays the table for you.

There is no extra window: everything is in the game's own list of keys at the bottom right of the screen.

Download: [Nexus Mods](https://www.nexusmods.com/crimsondesert/mods/5159) or
[Releases](https://github.com/tslaceo/CDRestlessGambler/releases).

## What it does

### Advice

On your turn, as soon as the keys for your move appear, one row of the list is lit in the colour of its move:

| Move | Colour |
|---|---|
| Check | blue |
| Call | green |
| Raise | orange |
| Half-Pot | yellow |
| All-in | red |
| Fold | grey |

The number at the left of the lit row is your chance to win the pot of this round if it comes to showing hands. It
counts what you can see on the table and how the others have bet; a tie counts as your share of the pot. The number is
about your hand, not about the move, so Fold has one too. 0% and 100% appear only when the outcome is certain.

The move is not picked by that number alone. For every move you can make, the mod plays the rest of the round out many
times and takes the move that does best. Only Fold is left out while you can Check, which costs nothing. The advice
leans to the careful side, but it can be All-in, and following it can lose you all the silver you brought to the table.

If the mod has no advice for a turn, for example because it could not read your hand, no row is lit.

### Cheaters

While an opponent who cheated can be caught, the Accuse row is lit in crimson, without a number. That lasts about 5
seconds and the game wants the key held down, so start at once. The game can show the Accuse row when nobody has cheated
too: if it is not lit, leave it alone. A wrong accusation costs you all your silver on the table.

The advice does not know who has cheated. If you let a cheater go, it still counts his hand as an honest one, so be
careful with it in that round.

### Autoplay

The row "Autoplay" stands in the same list: **D-pad down** on a gamepad, **F** on the keyboard. While autoplay is on, the
row says "Stop Autoplay". You can choose another button or remove autoplay, see [Settings](#settings).

- It makes the advised moves, presses Start for the next round and accuses cheaters. It never cheats for you.
- You still see the advice: it waits a second and a half before each move.
- To take over, press the same button again or just play: any move, Start, Back or Accuse you press yourself counts as
  usual and turns autoplay off. So does "Change Dice" or "Hide Hand", your own cheating: it is on the same key as
  Accuse. Looking at hands or at the help does not.
- While an accusation is judged the game shows no keys, and our row is gone too. Its button does nothing then, and
  autoplay stays as it was.
- It is off every time you sit down at a table.
- It stops by itself when it cannot go on: nobody is left to play against, you cannot afford the next round, the game
  does not offer Start, there is no advice for your turn, or the game does not react to its press. It also stops when
  the table closes, or when the game has not run the table for a while, as after loading a save: for more than two
  seconds between rounds, ten during a round.
- It does not leave the table for you.

**Autoplay bets your character's own silver, all that you brought to the table.** It can go All-in, and it can lose all
of it. What it loses is gone, the same as if you had played by hand.

## Settings

The first time you start the game with the mod, it creates `RestlessGambler.ini` in `bin64`, next to the log. Open it in
Notepad, change what you want and restart the game. The mod never overwrites the file.

| Line | What it does |
|---|---|
| `Autoplay=1` | `1`: autoplay is available. `0`: it is removed, the row and its button are gone |
| `AutoplayKey=F` | The key on the keyboard: `A C F G H L N O R S U Y`, `Enter`, `Backspace`, `Insert`, `Delete`, `Home`, `End`, `PageUp` or `PageDown` |
| `AutoplayButton=DpadDown` | The button on a gamepad: `DpadDown`, `DpadRight`, `L3`, `R3` or `L2` (`LS`, `RS` and `LT` are the same three on Xbox) |

- The best move, your chance to win and the light on Accuse are always on.
- S and L2 belong to Deceiver's Fedora. If you wear it at the table, choose something else. Up to version 1.1.1 autoplay
  was on these two.
- Write a name that is not in the list, and you get F or D-pad down. The same happens when a game update or another mod
  has put something else on your button at the tables. If `Autoplay=` has anything the mod does not understand, autoplay
  is removed. The log says so each time.

## What it knows and what it leaves alone

- The advice is worked out from your own hand, the cards and dice your opponents show, and their bets. The mod does not
  read their hidden cards and dice, so it can be wrong and it can lose.
- It knows the rules by which the game's opponents bet. It also reads two things from the game's memory that the screen
  does not spell out: how often each opponent makes mistakes, and whether someone is cheating right now.
- It does not change cards, dice, money, the opponents' chance to cheat or your saves. The game itself saves as always,
  with whatever you have won or lost by then.
- It does not change the game's files (the lit rows are added in memory) and does not go online.

## Requirements

- Crimson Desert on PC. This version is made for game version 2.07.03 (`CrimsonDesert.exe` 1.0.0.4090) from Steam.
- Nothing else to download: the loader the mod needs is in the archive.

## Install

**Vortex**

1. If Vortex does not manage Crimson Desert yet, install the
   [Crimson Desert Vortex Extension](https://www.nexusmods.com/site/mods/1746) by ChemBoy1.
   It may offer to install DMM, another mod manager. This mod does not need it.
2. Close the game, install `RestlessGambler-<version>.zip` in Vortex, enable the mod and deploy.

**By hand**

1. Close the game.
2. Extract `RestlessGambler-<version>.zip` into the game folder, the one that holds the folder `bin64`. Three files
   land in `bin64`, next to `CrimsonDesert.exe`:
   - `winmm.dll` - Ultimate ASI Loader, which loads the mod;
   - `RestlessGambler.asi` - the mod;
   - `RestlessGambler-licenses.txt` - the licenses.

It works if `bin64\RestlessGambler.log` is there after the game has started and the list of keys at a table has the row
"Autoplay".

**If another mod brings `winmm.dll` too**

Other mods for this game use the same loader, often under the same name, and one is enough for all of them. To see
whether a `winmm.dll` is this loader, open its Properties > Details: the description of the one in this archive is
"Ultimate ASI Loader". If the one from the other mod is too, it does not matter which of the two ends up in `bin64`,
whether Vortex puts it there or you do. By hand, keep the one that is there and add only the other two files.

**If there is no log**

Then the loader did not start the mod. Check that

- `winmm.dll` and `RestlessGambler.asi` are both in `bin64`, right next to `CrimsonDesert.exe`. An antivirus may have
  taken one of them away;
- `winmm.dll` is Ultimate ASI Loader and not another file of that name (Properties > Details, as above);
- in Vortex the mod is enabled and deployed;
- you have started the game again since you installed the mod.

If your other `.asi` mods work, move `RestlessGambler.asi` to the folder where they are, and leave no second copy in
`bin64`. With OptiScaler that folder is `bin64\plugins`. The log still appears in `bin64`.

## Remove

In Vortex, remove the mod and deploy. By hand, delete the three files from `bin64`, but leave `winmm.dll` if another mod
needs it. If you have moved `RestlessGambler.asi` to the folder of your other mods, delete it there. The mod's log stays
in `bin64` either way, and so do its settings: delete `RestlessGambler.log`, the older one with `.old` in its name and
`RestlessGambler.ini`. Your saves need nothing.

## The log

`bin64\RestlessGambler.log` starts afresh with the game; the one from the run before is kept as `.old`. The first line
has the version of the mod and of the game's exe. After that comes every round: the game, what was visible, the moves,
the advice with its number, what autoplay pressed and how the round ended. If something goes wrong, copy this file
before you start the game again and send it with your report.

## After a game update

The mod looks for the places it needs in the game's code. If an update has changed one of them, the mod switches itself
off: the game runs as if the mod were not there, and the log says what was not found. If only one or two of the three
games need that place, the mod still works in the rest. The advice comes back with a version of the mod made for the
update.

One place is different: where the game reads its list of keys. Without it everything works, but autoplay goes back to
L2 / S. The log says "Autoplay stays on S / L2" and why.

Another mod can change one of these places too, in memory, while the game is running. This mod then looks the place up
in the game's file, `CrimsonDesert.exe`, which it only reads, and works on top of the other mod's change. The log says
"Changed by another mod" and names the place.

If the place is still "not found", or something at the table does not work, another mod may be the reason. To find out,
start the game without your other mods that load code into it (`.asi` and `.dll` files), then put them back one at a
time.

## Known limits

- Only Duo, Five-Card and Banker's Dice. Risker's Dice and the other minigames are left as they are.
- Only the autoplay button can be changed. The other keys at the table are the game's own.
- Deceiver's Fedora itself has not been tested with the mod, only that S and L2 do nothing to autoplay
  any more.
- Our row is in the game's language only in English, Russian ("Автоплей") and Korean ("자동 플레이"). In every other
  language it says "Autoplay". The other words are the game's own.
- The page of another mod for this game warns that a loader named `winmm.dll` can get in the way of OptiScaler. The two
  have not been tested together.
- Installing with other mod managers, such as DMM, has not been tested.

## Build from source

You need Windows, Git for Windows and a folder of tools: `.tools` next to the repository's folder, or any other folder
whose full path is in `RG_TOOLS` (no spaces in it). It holds:

- `llvm-mingw-20261215-ucrt-x86_64` - the compiler, `llvm-mingw-20261215-ucrt-x86_64.zip` in
  [llvm-mingw 20261215](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215);
- `minhook-1.3.4` - the sources of MinHook, "Source code (zip)" in
  [MinHook 1.3.4](https://github.com/TsudaKageyu/minhook/releases/tag/v1.3.4);
- `asi-loader-10.1.4\dinput8.dll` - the loader, only for the release archive. It is in `Ultimate-ASI-Loader_x64.zip` in
  [Ultimate ASI Loader 10.1.4](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/tag/v10.1.4). `package.ps1`
  takes no other version of this file.

In Git Bash, from the repository's folder:

- `sh scripts/build.sh test` builds and runs the tests, without the game;
- `sh scripts/build.sh mod` builds `out/RestlessGambler.asi`;
- `sh scripts/build.sh tools` builds two programs that do not need the game to run:
  - `out/check_exe.exe <path of CrimsonDesert.exe>` tells whether the mod finds its places in that exe, for example
    after an update;
  - `out/match.exe duo 30,60,70 50` plays Duo for 50 seconds against a model of the table with three opponents of these
    skills (0 to 100) and counts how often the advice takes all the money. `five` and `dice` are the other two games;
- `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package.ps1` builds the mod and the archive
  `out/RestlessGambler-<version>.zip`.

Some tests need files that are not in the repository, and are skipped without them. Three variables say where the files
are:

- `RG_EXE` - the path of `CrimsonDesert.exe`. The test knows the addresses in version 1.0.0.4090;
- `RG_GAME_FILES` - a folder with the game's own `.uibinary` files that `tests/markup_test.cpp` names, unpacked from the
  game;
- `RG_ROUNDS` - a folder with recordings of rounds played in the game.

The numbers in `tests/data/*.txt` are hands, bets, decisions and advice worked out by a separate reference model of the
three games, which is not in the repository either. The tests compare the mod's rules and advice with them.

## Credits

- ThirteenAG - Ultimate ASI Loader, in the archive as `winmm.dll`. Built into it are MinHook, Hooking.Patterns, miniz,
  Zydis, safetyhook and injector, the work of their own authors.
- Tsuda Kageyu - MinHook, built into the mod together with Vyacheslav Patkov's Hacker Disassembler Engine.

## AI disclosure

The code, tests and documentation of this mod were written by Claude (Anthropic's AI model) under the direction of
tslaceo, who chose what it does, tested it in the game and decided what ships.

## License

MIT - see [LICENSE](LICENSE). The licenses of what else is in the archive are in [licenses](licenses): the loader and
the libraries in it, MinHook, and the MinGW-w64 runtime, which the compiler builds into the mod. The mod ships no files
of the game.

This is an unofficial mod. It is not made, endorsed or supported by Pearl Abyss.
