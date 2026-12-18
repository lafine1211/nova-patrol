# Nova Patrol

[日本語](README.md) | English

A command-driven space patrol game for the CardputerZero.
Plan a route across the galaxy, then fight raiders in a 3D view by typing commands.
No fast reflexes needed. The story, names, shapes and screens are all original.

## Modes

On the title screen, use F / X (up / down; the arrow keys work too) and Enter. Z / C (or the left / right arrows) choose the level, and G switches the display language (Japanese / English).

- **CONTINUE**: appears first, only when a suspended game exists. Resumes where you left off, at the level you saved.
- **START GAME**: the real game. A mission briefing (number of raiders, deadline) comes first.
- **DAILY GALAXY**: the same galaxy for everyone each day (its number comes from the date). If two devices show the same date, they get the same layout. Your best score of the day is kept and resets when the date changes.
- **TUTORIAL**: follow the on-screen guide to learn the map, warping, and `PHA` / `TOR` / `SHD` / `EVA` / `RET` by actually using them.
  It starts with a safe battle where enemies do not fire back; only the last fight fights back.
- **AUTOPLAY DEMO**: an AI picks routes and types commands one character at a time. Press any key to return to the title. It also returns to the title by itself when it finishes.
- **Sound effects**: synthesized effects and alarms. Press `M` on the pause screen (Esc) to turn sound on and off.
- **Voice**: a male English voice with 19 lines (`Red alert`, `Torpedo away`, `Warbird charging. Raise shields`, `Warbird destroyed`, `Locked on. Evade`, and more).
  Voice lines do not overlap in quick succession; urgent ones win. `M` mutes them together with the effects.
- **Music**: four original tracks (galaxy map, battle, flagship battle, hull in danger) that switch with the situation. On the device they play through PipeWire's `pw-play`. `M` mutes them too.
- **Display language**: English and Japanese. Press `G` on the title screen to switch (the choice is saved with your records). On the first launch it starts in Japanese if the environment language is Japanese (for example `LANG=ja_JP.UTF-8`). The voice stays English.
- **Text rendering**: text is drawn smoothly with the device's system font **Noto Sans CJK JP** (the `fonts-noto-cjk` package). It picks the Japanese face, so Japanese text uses Japanese glyph forms, not Chinese ones.
  All on-screen text is drawn this way (only the large title logo and the big score digits are bitmap). Without the system font, everything is drawn with the bitmap fonts (Misaki for Japanese).
- Autoplay during a game: press `A` on the pause screen. While it is on, `AUTO` shows at the lower right.

## Rules

- The galaxy is a 6x6 grid of sectors. Destroy every enemy before the deadline (30 days on NORMAL) to win.
- **Galaxy map**: pick a sector and press Enter to warp. Warping costs energy and days.
  On arrival, the sectors around you are scanned and their enemy counts appear.
  `B` marks a starbase. Arriving at a base (or pressing Enter on it) restores energy, hull, shields and torpedoes.
- **Battle**: starts when you enter a sector with enemies. It is turn-based: enemies move every time you enter a command.
  Energy and torpedoes are shared with the map. Only bases can resupply them.
- **Base supplies are limited** (2 to 3 refills per base). An empty base can only repair.
- **Sieges**: raiders may attack a nearby base. If you do not relieve it within 6 days, it is destroyed.
  Relieving it restocks that base and gives you torpedoes.
- **Reinforcements**: every 8 days, more raiders appear somewhere.
- **Ambush**: entering a sector you have not scanned lets the enemies fire first. Scan first and you fire first.
- **Events**: in unscanned quiet sectors you may meet a distress call (sometimes a trap), a drifting wreck, a trader, or an informant. Answer with Y / N (keys 4 / 5).
- Losing your ship is not the end. You retreat to the map with the enemies still there (it costs 4 days and leaves the hull at 30).
- If the days run out while enemies remain, you lose.

### Records screen

Press `R` on the title screen to open the records screen (Enter to go back).
- Per level: wins / games finished, win rate, best (rank and score), and days left on a win (best and average).
- Overall: raiders destroyed, flagships destroyed, bases saved, win streak (current and best), games started, and medals earned.
- Autoplay (including the demo) and the tutorial are not counted. A game you leave unfinished counts as neither a win nor a loss.

### Suspended games

- Press Esc on the pause screen, then Esc again to save and quit. The game also saves when the launcher asks it to exit.
- It saves automatically when you return to the galaxy map, but only after a big change (enemies, bases, upgrades, ships lost, or 3 or more days).
- On the next start, **CONTINUE** appears first on the title screen (showing days left, raiders left and the level).
- The save is deleted when the game is won or lost. The tutorial and the demo are not saved.
- The save file is `$HOME/.config/nova-patrol/save`. A save from another version of the game is discarded, not loaded.

### Levels, ranks and records

- **Levels**: EASY / NORMAL / HARD. They change the deadline and the enemy damage (34, 30 and 28 days).
- A win shows a **rank** (S / A / B / C) and a **score**. The score comes from days left, hull, bases standing, raiders destroyed and bonuses, and drops when you lose a ship.
  Rank thresholds are adjusted per level, so S is possible on every level. Only the score gets a level multiplier (EASY 70%, HARD 130%).
- **Medals** (five on the result screen; earned ones light up): SWIFT (10 or more days left), UNBROKEN (no ship lost), BASE GUARD (relieve a siege and lose no base), IRON HULL (hull never below 50), FRUGAL (150 or more energy left).
- The best score, rank and clear count for each level are saved in `$HOME/.config/nova-patrol/record` and shown on the title screen.
  Autoplay results (including the demo) are not recorded.
- At the lower right of the map, five medals (an icon and a tag: SW / UN / BG / IH / FR) light up in gold while that medal is still within reach.
  The icons are a lightning bolt (SWIFT), an anchor (UNBROKEN), a base dome (BASE GUARD), a shield (IRON HULL) and a battery (FRUGAL). They also appear on the result screen.
  You get a notice and a sound when you lose UNBROKEN, IRON HULL or BASE GUARD, or when BASE GUARD comes within reach.
- Every galaxy has a **number** (shown on the briefing and result screens). The same number gives the same layout. Press `R` on a result screen to replay the same galaxy (it counts as practice, so it does not affect the daily best).
- Destroying the flagship (WARBIRD) triggers a special effect and the voice line `Warbird destroyed`.
- When you lose, you get a hint based on how many ships you lost and how your bases fared.

### Long-range scan

On the galaxy map, put the cursor on an unscanned sector and press `L` to scan it and its surroundings. You see the enemy counts and can avoid ambushes.
It costs energy (8 + 3 per sector of distance); the cost is shown on the right.

### Battle bonus challenges

Each time you enter a sector with enemies, one optional challenge appears (at the left of the screen). Completing it adds 100 points. Breaking the condition changes the label to "BONUS FAILED".
The challenge depends on the galaxy number and the sector, so replaying the same galaxy gives the same challenges.

| Challenge | Condition |
| --- | --- |
| N TURNS | Destroy the enemies within one command per enemy (6 in the flagship's sector) |
| NO DAMAGE | Take no damage to hull or shields |
| TORPS ONLY | Win using only torpedoes, no phasers (not offered when you lack the torpedoes) |
| UNDER N NRG | Spend no more than 15 + 20 per enemy in energy |

The result screen shows how many you completed (BONUS 5/8) and the records screen shows the total.

### Intercepted transmissions (story)

After you clear a sector and return to the galaxy map, an intercepted raider log appears (the first six times). Press any key to close it (it closes by itself after 10 seconds).
Relieving a siege brings a message from the base, and destroying the flagship brings a final transmission. Bit by bit you learn who the raiders are and why they are here.
The win screen adds a line that depends on your rank.

### Sector features

About a quarter of the sectors have a feature (never a base or your starting sector). The same galaxy number gives the same layout.

| Feature | Effect |
| --- | --- |
| Nebula (purple, `N`) | Scans fail. You cannot see the enemies inside until you enter, which counts as entering unscanned, so enemies fire first |
| Asteroids (brown, `A`) | Rocks shield you: enemy shots hit 15 points less often and your torpedoes 20 points less often |
| Ion storm (blue, `S`) | Shields can only be raised to 60, and entering cuts them down to 60 |

Inside a nebula, purple, pink and blue mist drifts slowly across the battle background (the pattern is generated once after start-up).
Inside an ion storm, noise runs across the screen (sparks, streaks, and the occasional lightning).
While shields are up, the battle background gets a faint blue tint (a little stronger at the edges, fading as shields drop, and brighter for a moment when you are hit).

Features appear on the map once you scan close enough (a nebula only shows that it exists). In battle, the feature is shown at the left of the screen.

### Starbase upgrades

At a starbase, press `U` on the galaxy map to open the upgrade list (F / X to choose, Enter to buy, Esc to go back).
Each upgrade costs **2 base stock and 2 days**, and also resupplies you. There are five upgrades, each bought once and lasting until the end of the game.

| Upgrade | Effect |
| --- | --- |
| PHASER | `PHA` damage x1.25 |
| SHIELD | each shield point absorbs x1.5 damage |
| ARMOR | damage reaching the hull x0.75 |
| TORPEDO | torpedo capacity 8 -> 12 |
| ENGINE | warp energy x0.7 |

Stock is also used for resupply, so every upgrade you buy means fewer refills.

### Battle commands

| Command | Action |
| --- | --- |
| `PHA power target` | Phasers. Spends energy equal to the power; weaker against distant enemies. Example: `PHA 25 2` |
| `TOR target` | Torpedo. Limited in number but strong. It can miss |
| `SHD amount` | Pour energy into the shields (1 energy per point). **It does not use up the enemy turn**, so you can type another command right away |
| `EVA` | Evade. Enemy shots hit less often and enemies reposition |
| `DC` | Damage control. 15 energy repairs 20 hull. Takes one turn |
| `RET` | Retreat. If enemies remain, success is a roll (see below). A successful retreat takes 1 day |
| `HELP` | List of commands |

- Numbers can be left out. `PHA` alone uses the power shown on screen and the selected target.
- The 4 to 8 keys at the bottom are shortcuts while the command line is empty (4 `PHA`, 5 `TOR`, 6 `SHD 20`, 7 `EVA`, 8 `RET`).
- Left / right selects the target; up / down changes the `PHA` power.
- **Defense**: shields take enemy shots first, and only the damage they cannot absorb reaches the hull. When you see the flagship charging, `SHD` lets you prepare.
- **Enemy types and warnings**: maroon enemies are **Strikers** (`STK` in the list). After one normal shot they take aim.
  When an amber frame and `*` appear, a guaranteed hit (the normal damage) comes on the next enemy turn. `EVA` dodges it completely, and destroying the Striker stops it.
  The flagship's charge shows a red frame and `!`. Prepare for that one with `SHD`. While a warning is up, the screen tells you how to respond.
- Navy enemies are **Medics** (`MED`, in green). If a damaged ally is present, the Medic repairs it instead of firing, restoring 8 hit points.
  Destroy Medics first, faster than they can heal (they only act when there are other enemies).
- **Retreat odds**: about 55%. `EVA` just before raises it; the flagship or close enemies lower it.
  A failed retreat gives the enemies a free turn. The chance is shown when you fail.
- **Allied patrol**: when your hull is in danger, an allied patrol ship may arrive (it destroys one enemy and restores hull and shields; at most twice per game).

### Galaxy map keys

| Key | Action |
| --- | --- |
| Arrows (or F / Z / X / C, W / A / S / D) | Move the cursor |
| Enter / 8 | Warp |
| 4 / 5 | Jump the cursor to the nearest base / enemy (or unscanned sector if none) |
| 7 | Move the cursor back to your ship |
| L | Long-range scan of the cursor sector |
| U | Starbase upgrades (at a base) |
| 6 / Esc | Pause |

## Implementation

- Software rendering in C11 (3D surfaces are filled with a z-buffer). The screen is 320x170 RGB565.
- On the device it writes straight to `/dev/fb0` and reads the keyboard from evdev (`src/platform_linux.c`). It uses no network.
- Desktop play uses SDL2 (`src/platform_sdl.c`).

## Build

```sh
make test      # headless tests (autoplay, demo, the 13 tutorial steps, and more)
make sim       # desktop play (needs SDL2) -> ./nova-patrol-sim
make device    # build on the device (arm64 Linux) -> ./nova-patrol
scripts/build-deb.sh   # build an arm64 deb with Docker -> dist/
python3 tools/make_sounds.py assets/sounds   # regenerate the sound effects
python3 tools/make_voice.py assets/voice     # regenerate the voice (needs espeak-ng)
python3 tools/make_music.py assets/music     # regenerate the music
```

## License

MIT

Text is drawn with `stb_truetype.h` (public domain / MIT, Sean Barrett, in `src/vendor/`). The system font is not bundled (Noto Sans CJK is under the SIL Open Font License).

For the bitmap Japanese text (used when the system font is missing), the game embeds only the glyphs it needs from the **Misaki font** (c) 2002-2021 Num Kadoma, 8x8 dots, <https://littlelimit.net/misaki.htm>.
The Misaki font may be used, copied and distributed freely, with or without modification, commercially or not (no warranty).
The original notice is in `assets/font/misaki-LICENSE.txt`.

## Adding or fixing translations

- Screen text is written in the source as `T("English original")`. The Japanese translations are in `tools/lang_ja.py`.
- After editing them, run `python3 tools/make_lang.py <misaki_gothic.bdf>` to regenerate `src/lang_ja.h` (the translation table) and `src/font_ja.h` (the glyphs in use).
  The `bdf` file is the BDF edition of the Misaki font from its author.
- `make test` checks for missing translations and for mismatched format specifiers (`%d` and so on).
