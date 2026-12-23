# Multivania III: player and developer guide

The [README](../README.md) covers what this project is, the disclaimer, getting the ROM and building. This guide covers everything else.

## Controls

Everything is remappable in **Settings**: Multivania III ▸ Settings… (⌘,), Game ▸ Settings…, or Esc (or F1) while playing. Esc closes it again. The Settings window opens over the game, full screen included:

- **Controls tab.** Pick a player (1–8) and choose which controller drives him: None, Automatic (controller N for player N), or a specific controller. Each action (Up, Down, Left, Right, Jump, Attack, Start, Select) has two keyboard slots and two controller slots. Click a slot, then press a key or controller button. Esc cancels, Delete clears, and Restore Defaults resets that player. Shift, Control and Option can be bound on their own, left and right separately.
- **Players tab.** How many players can join (up to 4, or 6 or 8 experimental) at the top, then each player's colour: Classic (the game's own colours, for player 1), Red, Crimson, Sunset, Gold, Lime, Green, Forest, Teal, Cyan, Blue, Navy, Indigo, Purple, Pink, Magenta, Brown, Silver, White or Shadow (defaults Classic, Green, Blue, Purple, and Gold, Red, Cyan, Pink for players 5–8). His name and health bar in the HUD use the same colour.
- **Display tab.** Window size (2×–5×), pixel shape (8:7 like a TV, or square), and the FPS counter.
- **Picture tab.** A preset (Original, Vivid, Extra Vivid, Bright Arcade, Retro TV, Dark Castle, Soft Pastel, Old Film, Black & White, also under View ▸ Picture), the colour palette (Standard, TV composite, Sepia, Black & white), saturation, brightness, contrast, midtones (gamma), scanlines, and smooth pixels. Moving any slider makes it Custom.
- **Sound & Game tab.** Volume, original sprite flicker and original slowdown.
- **Save States tab.** Nine slots, each with a picture of the moment it was saved, the area, and when. Save, Load (closes Settings and carries on from there) and Delete (asks first) on each slot; the current slot is outlined. Show Folder opens the folder they're kept in (`~/Library/Application Support/Multivania III/States`). The States menu has the same slots, with ⌘S / ⌘L for the current one.

Settings are saved between launches, and the game pauses while Settings is open.

Default keyboard layout:

| | Player 1 | Player 2 | Player 3 | Player 4 |
|---|---|---|---|---|
| Move | Arrow keys | W A S D | I J K L | (unbound) |
| Jump (A) | X | G | M | |
| Attack (B) | Z | F | N | |
| Start | Return | 1 (join) | 7 (join) | |
| Select | Tab | 2 | 8 | |

By default, controllers 1–8 drive players 1–8 (keys for players 4–8 start unbound; assign them under Controls). The bottom face button is attack, the right face button is jump, Menu is Start and Options is Select. The D-pad and left stick both move. The game's own controls are unchanged: Up + Attack throws the sub-weapon, Down crouches and goes down stairs, Up climbs stairs, Select switches between Trevor and his partner, and Start pauses (player 1 only).

Xbox, PlayStation, Switch Pro and other controllers macOS supports are read through Apple's GameController framework. Any other USB or Bluetooth gamepad (generic USB pads, SNES-style pads, arcade sticks, 8BitDo in D-input mode) is read directly over HID; its buttons show in Settings as Button 1, Button 2 and so on.

Menu shortcuts: ⌘P pause, ⌘R reset, ⌘S quick save, ⌘L quick load (both use the current slot), ⌃⌘1–9 save to a slot, ⌥⌘1–9 load a slot, ⌃⌘F full screen, ⇧⌘F FPS counter.

**FPS counter.** View ▸ Show FPS (⇧⌘F), or the checkbox in Settings ▸ Display, shows frames shown per second and game frames per second in the top-left corner. The second one follows the game's own frame counter, so it drops if the game itself lags. It turns red below 58.

## Co-op for up to four players

Players 2, 3 and 4 join at any time during play by pressing **Start** on their controller (or their Start key). A new player appears on player 1's spot (as soon as player 1 is on his feet) as Trevor, with full health, five hearts and three lives, in his own colour.

**Characters.** Everyone starts as Trevor. When the team meets a partner (Sypha, Grant or Alucard), every player can switch between Trevor and that partner with **Select**, on his own, whenever he's standing on the ground: four Syphas at once is fine. The team has one partner at a time, as in the game: taking on another replaces him for everyone, and anyone playing the old one is Trevor again the next time he switches. Each player is drawn with his own character's patterns and colours, with his player colour on the character's clothes (Sypha's robe).

**The HUD.** Once anyone has joined, the game's status bar is replaced by the first Multivania's co-op HUD, drawn with the game's own font and icons. Players 1 and 2 sit side by side at the top, players 3 and 4 in a strip at the bottom:

    P1-03 ▮▮▮▮▮▮▮▮  II      player and spare lives, health bar, double/triple shot
          ♥-05   🗡       hearts and sub-weapon

During a boss fight a `BOSS` bar shows the boss's health under the blocks. While a player is down, his block shows a `WAIT n` countdown to his respawn; when he's out of lives, `GAME OVER`; before he joins, a blinking `PUSH START`. In one-player play the game's own status bar stays. A `P2`-style tag in the player's colour floats over him for two seconds when he joins or comes back (hold **Up + Select** to show yours), his health flashes white when he's hit, and it blinks red at a quarter of his health or less.

**No time limit.** As in the first Multivania, the clock is stopped: nobody runs out of time.

**Items work as in the first Multivania:** each player has his own health, hearts, sub-weapon, double/triple shot, whip level and lives, for Trevor and for his partner. Whoever picks something up gets it. The team shares the score and the partner. A new player starts with five hearts.

**The rules,** the same as in the first Multivania:
- **Camera.** Anyone walking past the middle of the screen pushes it along (one player a frame), at his own speed, and everyone else stays where they are in the room. Nobody can push it away from a player standing at the other edge: they walk on instead, up to the edge of the screen. A player who is down doesn't hold it. In rooms that scroll up and down, player 1 can't scroll it away from someone at the top or bottom edge either.
- **Leaving a room.** Anyone can lead: whoever walks off the end of a room, climbs a staircase into the next one or goes through a door takes the team along. The others disappear and reappear on player 1 in the new room as soon as he's on his feet, with no invincibility.
- **Stairs.** A player on a staircase stays on it. If the screen can't scroll because someone is at the other edge, he waits at the edge of the screen instead of stepping off it. A teammate who climbs out of the top of the screen, or is left above or below it in a room that scrolls up and down, comes back on player 1, with no life lost.
- **Enemies** go after the nearest player who is up.
- **A player going down** (out of health, or falling into a pit) loses a life and comes back on player 1 after 10 seconds, with full health. His fall doesn't stop the music.
- **Player 1 going down** while a teammate is up doesn't stop the game: he loses a life and comes back on a teammate after 10 seconds. Meanwhile an invisible stand-in follows the leading teammate (so the camera follows him), and can't be hit or pick things up.
- **Out of lives**, a player sits out (`OUT`) while the others carry on, including player 1. He's back with fresh lives when the team reaches the next block, or when everyone is down and the game restarts the block.
- **Everyone down:** the game does what it does when Trevor dies: the block restarts and everyone comes back. It's game over only when the whole team is out of lives.
- Nobody takes anyone else's lives.

## Six and eight players (experimental)

Settings ▸ Players ▸ Players: "Up to 6" or "Up to 8". Players 5–8 join like 2–4, by pressing Start on their own controller (Automatic gives controller N to player N; keyboard keys for players 4–8 start unbound, assign them under Controls). They have everything players 2–4 have, and their blocks are in a strip at the bottom of the screen. Choosing fewer players again sends the extra ones out. More players also means more of them holding the screen at its edges, and fewer sprites left for enemies in busy rooms.

### How it works

The game keeps everything about the player in entity slot 0 and slots `$13`–`$16` (his whip and thrown weapons) of its entity arrays (7 arrays of 28 entries at `$0400`, then 16 of 23 at `$04C4`), plus a handful of zero-page bytes: which of the two characters he is (`$3B`), health (`$3C`), hearts (`$84`), sub-weapons and double/triple shot for Trevor and the partner (`$85`–`$88`), whip levels (`$8E`–`$8F`), being hit (`$80`–`$82`, `$8B`, `$90`–`$91`), dying (`$BF`) and a few more. Each extra player is another copy of all of that (`src/coop.c`).

Each frame, right after the game has run the player (fixed bank `$F52B`, or `$F5D3` in rooms that scroll up and down), the port swaps each extra player's copy in, gives the game his controller (`$26`/`$28`), runs the player's update again (bank 14 `$8A59`, which skips the clock and the stopwatch), and swaps back; the team's state (mode, camera, time, scroll direction) is put back after his turn. After the enemies have moved and been checked against player 1 (`$FE86`) it does the same with each enemy's collision checks (bank 11 `$B1FB`): his weapons against enemies, enemies and items against him. When the game builds its sprite list (bank 13 `$8041`, after every entity), the others are drawn with the game's own drawing code (`$8079`). The runtime draws each extra player's sprites with his character's two pattern banks and palette, whatever player 1 is.

The hooks (the `HOOKS` table in `tools/recomp.py`):
- **Camera.** The player's horizontal move (bank 14 `$8740`) asks for a scroll when he walks past the middle (`$875D` right, `$8792` left; `$86F7`/`$870D` up and down); the hook makes him walk on instead when someone is at the other edge. If player 1 doesn't scroll and a teammate asked to, the camera routine (`$D175`) is run with his speed, and afterwards (`$F539`) everyone who didn't scroll is moved back by the distance the camera moved (`$6E`).
- **Room exits** (`$E69A`): only player 1's walk to the end of a room changes the room.
- **Enemies** (`$FE15`–`$FE73`): while each enemy moves, slot 0 shows the nearest player, and player 1 is put back right after.
- **Player 1 going down:** with a teammate up, player 1's dying state (`$26`) is noticed after his update and turned into a stand-in; his collisions (bank 11 `$B1FB`) are skipped and he reads no buttons (`$F51B`). A teammate's death is noticed when his turn would start the game's life-lost mode (`$18` = 5, set at bank 14 `$8BAD`). The death tune (sound `$4E`, `$E25F`) isn't played for a player's fall while someone is up.

When nobody has joined, none of this changes anything and the game is as it was.

## Windows and Linux

`./build_sdl.sh` builds the same game with SDL2 (`src/main_sdl.c`) into `dist/windows/` or `dist/linux/`. Same runtime, same co-op, same options; only the window, sound and input layer differs.

- **Windows:** run `Multivania III.exe`. Keep `SDL2.dll` and `cv3.nes` in the same folder. Windows may warn that the app is from an unknown publisher (it isn't signed): More info ▸ Run anyway.
- **Linux:** run `./multivania3` with `cv3.nes` beside it. Needs SDL2 (`sudo apt install libsdl2-2.0-0`, or your distribution's SDL2 package).

Controls and settings work like the Mac app, with the Settings menu drawn in the game window:

- **Esc** (or F1, or a controller's Guide button, or Back + Start together) opens Settings: Save States, Controls, Players, Display, Picture, Sound & Game, Reset Game, Quit. Arrow keys or the D-pad move, Enter or A chooses or changes, Left/Right change a value, Esc or B goes back. The game pauses while it's open.
- **Save States** shows the nine slots with pictures. Enter/A loads, S/X saves to the selected slot, Delete/Y twice deletes.
- **Controls:** pick a player and his controller (Auto, None, or controller 1–8), then each action's two keyboard and two controller slots. Enter/A then press a key or button (or push a stick or trigger); Backspace clears.
- **Hotkeys:** F5 quick save, F8 (or F9) quick load, F6/F7 previous/next slot, F2 pause, F3 FPS counter, F11 or Alt+Enter full screen.
- Settings are kept in `settings.ini` and save states in `States/`, in `%APPDATA%\Multivania III` on Windows and `~/.local/share/Multivania III` on Linux. The ini file can be edited while the game is closed.

The menu font (`src/font_sdl.h`) is generated from GNU FreeFont's FreeMono Bold by `tools/mkfont.py`.

## The cartridge

Castlevania III (USA) runs on Nintendo's MMC5 (iNES mapper 5) with 256 KB of program ROM, 128 KB of graphics ROM and 8 KB of RAM. The runtime implements what the game uses: program mode 2 (a 16 KB bank at `$8000` from `$5115`, an 8 KB bank at `$C000` from `$5116`, the last 8 KB fixed at `$E000`), the 1 KB graphics banks in two sets (`$5120`–`$5127` for sprites, `$5128`–`$512B` for the background, as the chip uses them with 8×16 sprites), the nametable mapping (`$5105`: either of the console's two, the chip's own 1 KB, or fill mode with `$5106`/`$5107`), the scanline interrupt (`$5203`/`$5204`) that splits the status bar from the playfield, the multiplier (`$5205`/`$5206`) and the RAM at `$6000`. The US cartridge has no extra sound channels.

The game runs its whole frame from the vertical-blank interrupt and sets `$1B` while it's busy. The runtime's "no slowdown" option uses that flag: when the next frame would start while the game is still working on the last one, the picture chip waits at the start of vblank until it's done.

The recompiler (`tools/recomp.py`) makes one C function per region: each 16 KB bank as seen at `$8000`, each 8 KB bank the game ever maps at `$C000` (banks `$1E` and `$07`), and the fixed bank.

## App icon

Put a square `icon.png` (1024 × 1024) in `icon/` and rebuild: the build makes the macOS and Windows icons from it. [`icon/README.md`](../icon/README.md) has the details. Without one, the builds use the default icon in `mac/icon/`, drawn by `tools/mkicon.py`.

## Layout

- `tools/recomp.py`: the recompiler (6502 → C). Its `HOOKS` table is where the port calls into C at specific game addresses.
- `gen/`: the generated C (about 75,000 recompiled instructions).
- `src/runtime.c`: graphics, sound, input, the MMC5 chip and interrupts.
- `src/coop.c`: players 2–8 and the co-op HUD.
- `src/settings_mac.m`, `src/prefs_mac.m`: saved settings and the Settings window.
- `src/main_mac.m`: the macOS front end (AppKit, Core Animation, Core Audio, GameController).
- `src/gamepads_mac.m`: one combined controller list (GameController plus generic HID gamepads through IOKit).
- `src/main_sdl.c`: the Windows/Linux front end (SDL2), with its in-game Settings menu.
- `build.sh`, `build_sdl.sh`, `build_headless.sh`: build the Mac app, the SDL2 version, and the test harness.
- `src/main_headless.c`: the test harness used during development (scripted input for all eight players, screenshots, save states, memory dumps).
- Testing a stage or a boss: the game's debug mode picks any room. With the test harness, `CV_RAMSET="1000:18:7,1000:19:0,1080:32:G,1080:33:S,1080:34:R"` on the title screen, then Start, starts room group G, section S, room R (group `$0E` is the castle keep).
- `tools/dis.py`: a disassembler that reads your ROM (development only).
- `tools/check_clean.py`: checks that nothing from the game is about to be committed.
- `tools/mkicon.py`, `tools/mkbanner.py`, `tools/mkfont.py`: make the app icon, the README banner and the SDL menu font.
- `third_party/`: licenses of third-party material.

Any code the analysis didn't find runs through a small interpreter generated from the same instruction templates. The test harness can write the addresses it ran (`CV_PROFILE=file`), and any `tools/profile*.txt` lists are fed back into the recompiler.
