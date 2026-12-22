# GTA Vice City for PSP (reVC PSP) — V5.5

A native port of GTA Vice City to the Sony PSP: **PSP-2000, PSP-3000, PSP Go and PSP Street (E1000)**.

Follow the project on **Instagram** and **YouTube**: **@PSPNATIVEPORTS**
It is not an emulator: the game code is compiled for the PSP's CPU and draws with the PSP's
graphics chip (the GE) through a new PSP backend for librw (`vendor/librw/src/psp`). Sound
effects, radio, cutscene music and mission speech play through the PSP's sound hardware, with
the MP3 streams decoded by its Media Engine.

**This port is based on the source code of reVC, the reverse-engineered GTA Vice City by the
re3/reVC team. Many thanks to them: without their
work this port would not exist.**

**No game files are included.** You need your own copy of GTA Vice City for PC.

## What you need

- A PSP-2000, PSP-3000, PSP Go or PSP Street (E1000) that runs homebrew (custom firmware such
  as ARK-4/ARK-5, PRO or ME).
- **PSP-1000:** not supported yet. We are collecting donations to buy a PSP-1000 to test the
  game on it; if you'd like to help, contact us on Instagram or YouTube (@PSPNATIVEPORTS).
- Your GTA Vice City PC folder (any PC release).
- From the `release/V5.5` folder of this repository: `EBOOT.PBP` (the game for the PSP).
- The converter for Windows, `VCPSPConverter.exe`, with its `gamefiles` folder next to it (from
  the `VCPSPConverter-windows` download of the repository's builds, or built from
  `utils/pspconv`). It turns your PC game data into PSP data.
- About 450 MB free on the Memory Stick, or about 1.9 GB with the full sound.

## Step 1 — Convert your game with VCPSPConverter.exe

Start `VCPSPConverter.exe` (keep the `gamefiles` folder next to it) and fill in its window:

1. **Your GTA Vice City folder**: the PC game folder (the one with `gta-vc.exe`). It is only
   read, never changed.
2. **Output**: a **game folder** for `PSP/GAME` (a new or empty folder, for example
   `C:\VC-PSP`), or an **ISO file** or a **CSO file** (a compressed ISO) with the game and its
   `EBOOT.PBP` in it, for a CFW that starts ISOs (see Step 2). For an ISO or CSO, also choose
   the `EBOOT.PBP` that goes in (the one for the PSP model you choose below; one next to the
   converter is filled in).
3. **PSP model**: PSP-2000/3000/Go/Street, or PSP-1000 (it ticks 16 colours for you; the
   files are otherwise the same).
4. **Texture size**, for every texture (world, people, vehicles, menus, fonts): its **original
   size**, **2x smaller** (128x64 becomes 64x32; the default) or **4x smaller** (128x64 becomes
   32x16; fonts, menus, loading screens, the HUD, the radar map (`radar*.txd`) and the weapons
   (`ruger.txd`, `colt45.txd`...: the HUD's weapon icons are in them) only 2x, so their text,
   the streets and the icons stay readable).
   Textures keep their shape; one bigger than 512 px (the PSP's limit) becomes 512.
   **World textures with 16 colours**, for any PSP: half their memory, looks almost the same;
   people, vehicles, weapons, fonts, menus and the radar map keep 256. Choosing the PSP-1000 ticks it (it has
   half the memory), but you can untick it.
5. **Sound**: none, sound effects only (`SFX.RAW`, `SFX.SDT`), or everything (radio, cutscene
   music, mission speech: about 1.4 GB). Without sound the game runs silent.
6. **Malibu club: 16 dancers instead of 25** and **Riot mission: 16 rioters instead of 21**:
   both on by default; they make those places run faster (see below).

Press **Convert**. It takes a few minutes and shows what it does. The output folder then has
everything the PSP needs: `anim`, `data`, `models`, `TEXT`, `txd` (and `Audio` if you chose
sound), with:

- the textures at the size you chose, turned into palettes and arranged the way the PSP's GE
  reads them fastest, in the loose `.txd` files and inside the archives (`models\gta3.img`,
  `anim\cuts.img` and any other `.img` with its `.dir`, which are rebuilt);
- the animations pre-compressed, on every PSP model (`anim\ped.ifp`, the ones in
  `models\gta3.img` and the cutscenes' in `anim\cuts.img`), so loading one needs no extra
  memory or time. Every PSP EBOOT from the `dca3-optimizations` branch on keeps them
  compressed in memory (before, only the PSP-1000 one did); an older PSP-2000 EBOOT can't
  read them;
- the collision (`.col`: `downtown.col` and the other areas' in `models\gta3.img`, the loose
  ones in `models\coll`) in a compact layout, like the Dreamcast port's: positions as 16-bit
  numbers and triangles with 16-bit indices, the way the game keeps them in memory anyway, so
  the files are about half the size and are copied straight in instead of converted while
  driving (`downtown.col`: ~494 KB to read before). The game gets exactly the same collision.
  It needs an EBOOT from `dca3-optimizations` of December 5, 2026 or later; older ones can't
  read it;
- the sound effects as `Audio\SFX.ADP` instead of `SFX.RAW` (when the sound is copied), already
  in the 4-bit ADPCM the game keeps them in with `sfx_adpcm=1`: the PSP reads a quarter of the
  bytes for each sound and doesn't encode it while loading (in chases up to ~3 ms a frame and a
  third of a second of Memory Stick reading every 60 frames), and the folder is about 3/4 of
  `SFX.RAW`'s size smaller. With 16-bit sound (`sfx_adpcm=0`) the game decodes it while
  loading (the 4-bit sound's quality then, a little hiss). An `SFX.RAW` from converting
  before is deleted from the output folder. It needs an EBOOT from `dca3-optimizations` of
  December 5, 2026 or later: older ones have no sound effects without `SFX.RAW`;
- every model (`.dff`), loose or inside an archive, ready for the PSP's graphics chip, on
  every PSP model (**Models ready for the PSP**, on by default): like the Dreamcast port does for its own, the converter makes on the
  PC the copy of each model the PSP would make the first time it's drawn, and stores that
  instead of the PC data (float positions, normals, UVs, colours and two copies of the
  triangles). The models take about half the space (the yacht: 256 KB -> 140 KB), load
  without the PC data passing through memory, and need no converting on the PSP. Skinned
  models (the player, people, cutscene characters) become the batches the PSP draws them in
  (triangles sorted by bones, batches of the number of bones that comes out smallest, 16 bit
  positions and UVs, only as many weights as the batch has bones, 8 bit indices in strips,
  vertices the PC file has twice stored once; the PC weights and bone indices are dropped):
  about 2.5 times smaller, as dca3's (`CSdiaz.dff`: 140 KB -> 57 KB; dca3's 55 KB). This
  needs an EBOOT built from the
  `dca3-optimizations` branch or later; an older one leaves those models invisible, so untick
  it for one;
- `data\main.scm` with the changes you ticked;
- this port's own files from `gamefiles` (menu texts, button pictures, fonts) over the game's.

It doesn't copy what the PSP doesn't use (`movies`, `mp3`, the PC program).

**main.scm changes.** They are made in place without moving any code, so saves keep working.
They are made only to the PC `main.scm` they were written for: the converter checks the exact
bytes first. When your `main.scm` is different (another release, a modded script) it is still
copied, unchanged, and the log says which change wasn't made. Their source is in the
[UndefinifiedMiami](https://github.com/darkpigeon/UndefinifiedMiami) scripts, branch
`psp-fewer-dancers` (`main/interiors.sc`, `main/lawyer4.sc`).

- Malibu: the club's script creates 25 dancers when you walk in; it creates 16. The bar's five
  and the bouncers stay.
- Riot: the mission creates 16 of its 21 rioters. The riot still starts when you anger more than
  3 of them or kill more than 2.

**From the command line** (Windows or Linux), `pspconv.exe` does the same:

```
pspconv.exe "C:\Games\Vice City" "C:\VC-PSP"                        (PSP-2000 and later)
pspconv.exe "C:\Games\Vice City" "C:\VC-PSP" lite low --size quarter (PSP-1000, 16 colours, 4x smaller)
pspconv.exe "C:\Games\Vice City" "C:\VC-PSP" low --audio sfx        (16 colours, sound effects)
```

Other words: `--size original|half|quarter` (default `half`), `--audio none|sfx|all`,
`--no-dancers`, `--no-rioters`, `--no-native-models`, `--extras <gamefiles folder>`. `low` also works on data that is
already converted (textures already converted keep their size).

An ISO or CSO instead of a folder: give the file and the `EBOOT.PBP` to put in (the ending,
`.iso` or `.cso`, says which; `--iso` / `--cso` to choose anyway):

```
pspconv.exe "C:\Games\Vice City" "C:\VC-PSP\vicecity.iso" --eboot EBOOT.PBP low --audio sfx
pspconv.exe "C:\Games\Vice City" "C:\VC-PSP\vicecity.cso" --eboot EBOOT-PSP-1000\EBOOT.PBP lite low
```

The files are made in a folder next to the ISO first (`vicecity.iso.files`, deleted at the
end), so it needs about the game's size free again while it works.

## Step 2 — Put the game on the Memory Stick

**An ISO or CSO:** copy it into the `ISO` folder of the Memory Stick (`ISO/vicecity.iso`; PSP Go:
on the internal storage or the Memory Stick Micro) and start it from Game > Memory Stick. It
needs a CFW that starts ISOs (ARK-4/ARK-5, PRO, ME). The game writes its `psp_settings.txt`,
`reVC_log.txt` and menu settings into a save folder of its own, `PSP/SAVEDATA/REVC00001SYS`
(shown as "Settings and log" in Saved Data), next to its save slots; edit `psp_settings.txt`
there. A CSO is smaller (about a third for the game's files; the sound hardly shrinks) and
loads a little slower, as the PSP unpacks it. The PSP-2000/3000/Go version uses the extra
memory those PSPs have, which a CFW only gives a game started from an ISO when told to: turn on
**Use Extra Memory** (ARK) or **Force High Memory Layout** (PRO) for games in the CFW's
settings, or the game says it hasn't enough memory.

**A game folder:**

1. Create a folder for the game in `PSP/GAME/` on the Memory Stick, for example
   `PSP/GAME/Vice City/` (PSP Go: on the internal storage or the Memory Stick Micro).
2. Copy `EBOOT.PBP` into it (the PSP-1000 has its own, `EBOOT-PSP-1000`).
3. Copy everything in the converter's output folder into it.

The folder should look like this:

```
PSP/GAME/Vice City/
    EBOOT.PBP
    anim/
    Audio/          (if you chose sound)
    data/
    models/
    TEXT/
    txd/
```

Start the game from the XMB (Game > Memory Stick). Plugins (cheat devices, screen recorders,
music players) slow the game down: start it with plugins off. The game sets the CPU to 333 MHz
itself.

## Controls

The layout follows GTA Vice City Stories on the PSP. Options > Controller Setup shows a PSP
with every button, and the game's help texts name the PSP buttons.

| PSP | On foot | In a vehicle |
|---|---|---|
| Analog nub | Move | Steer (bikes: lean) |
| Cross | Sprint | Accelerate (helicopter: up) |
| Square | Jump | Brake / reverse (helicopter: down) |
| Circle | Attack / fire | Vehicle weapon, drive-by, helicopter guns |
| Triangle | Enter vehicle | Exit vehicle |
| R | Target / aim (hold) | Handbrake (helicopter: turn right) |
| R + d-pad down | Free aim over the shoulder, the nub aims (pistols, SMGs, shotguns, flamethrower, minigun) | - |
| L | Camera behind the player | Helicopter: turn left |
| L + analog | Look around | Look left / right / behind |
| L + R | Look behind | - |
| D-pad left / right | Previous / next weapon (sniper rifle, rifles, rocket launcher: fine aim) | Radio station (tank, fire truck: turret) |
| D-pad up | - | Sub-mission (taxi, vigilante...) |
| D-pad down | Crouch | Horn / siren |
| Select | Camera mode | Camera mode |
| Start | Pause menu (in cutscenes too, as in GTA III) | Pause menu |

In the menus the d-pad moves, Cross selects, Triangle goes back (on the pause menu: back to
the game). HOME quits.

**Map and GPS:** in the pause menu map, the d-pad / nub moves the map, R zooms in, L zooms out,
Cross sets or removes a waypoint, Square shows or hides the legend. While you drive, the road
route to the waypoint is drawn in purple on the radar and the map. During a mission, without a
waypoint of your own, the GPS leads to the mission's blip.

**Cheat menu:** hold L + R and press Select (in game, not during cutscenes). Up / down chooses,
left / right changes the weapon set or the vehicle (L / R: 10 vehicles at a time), Cross applies,
Circle closes. It has health + armour, remove wanted level, three weapon sets, money and a
spawner with every car, bike and helicopter.

## Saves

- Saves go into the PSP's **Saved Data Utility** (`PSP/SAVEDATA/REVC00001SLOT1` to `SLOT8`), with
  an icon and the mission name, so you can copy, back up or delete them from the XMB.
- The game starts straight into the save you made or loaded last, like Vice City Stories.
  Hold **L** while it starts to get the main menu instead.
- **Using your PC saves:** the PC game keeps them in `Documents\GTA Vice City User Files\`
  (`GTAVCsf1.b` to `GTAVCsf8.b`). Make a folder `pc_saves` next to `EBOOT.PBP` and copy them into
  it. At the next start, `GTAVCsfN.b` goes into slot N (it replaces the PSP save in that slot) and
  is renamed `GTAVCsfN.b.imported`. Then load it from the menu.

## Settings (`psp_settings.txt`)

At its first start the game writes `psp_settings.txt` into its folder (started from an ISO or
CSO: into `PSP/SAVEDATA/REVC00001SYS`). Edit it on the PC (or
delete it to get the defaults back) and restart the game.

| Setting | Default | Meaning |
|---|---|---|
| `draw_distance` | 450 (PSP-1000: 120, at most 250) | The furthest the world is drawn, in metres. With `auto_quality` on it's the upper limit. Not in cutscenes: from the script's `START_CUTSCENE` to its `CLEAR_CUTSCENE` the world is drawn up to 800 m (PSP-1000: 500; `PSP_CUTSCENE_DRAW_DISTANCE`, psptune.h, no setting), or less where the weather or time of day has the fog closer. |
| `min_draw_distance` | 400 | The shortest draw distance `auto_quality` may use. |
| `auto_quality` | 1 | Holds the frame rate: when frames get slow, detail switches to low models sooner, then the draw distance comes in, then people and cars are thinned out (never below 80%). 0 = fixed settings. |
| `lod_scale` | 0.60 | How far detailed models are kept before the low detail ones. |
| `ped_density` | 1.00 | Amount of people (0 - 2, 1 = like the PC game). |
| `car_density` | 0.90 | Amount of traffic (0 - 2). Police cars chasing you (2 stars and up) don't count against it. |
| `shadows` | 1 | 0 off, 1 player and cars, 2 everything. |
| `particles` | 0 | 0 half the smoke and sparks, 1 all. |
| `detail_water` | 0 | 1 = the PC's wavy water near the camera. |
| `car_reflections` | 0 | 1 = shiny reflections on cars. |
| `colour_filter` | 2 | 0 off, 1 PC, 2 VCS style, 3 PS2. |
| `motion_blur` | 1 | Trails when driving fast, like VCS. 2 = stronger, 0 = off. |
| `fps_target` | 30 | 30 or 20. |
| `fast_hud` | 1 | Builds the HUD every other frame (saves 2-3 ms per frame). |
| `audio` | 1 | 0 = no sound. |
| `music` | 1 | 0 = sound effects only (no radio, cutscene music or speech). |
| `audio_rate` | 16000 | Sound output rate: 11025, 16000 (like LCS/VCS), 22050 or 44100. |
| `sfx_cache_kb` | 3072 (PSP-1000: 512, at most 768) | Memory for sound effects. A sound whose sample isn't in it yet plays as soon as it's read (up to 0.3 s late; the log's `audio:` line counts these) instead of not at all. |
| `sfx_adpcm` | 0 (PSP-1000: 1) | 1 = sound effects and speech are kept as 4-bit ADPCM: read already encoded from `Audio/SFX.ADP` when the converter made it (a quarter of the reading), else encoded as they're read from SFX.RAW: a quarter of the memory, a little hiss. With 0 and only `SFX.ADP` (the converter's), it's decoded to 16-bit while loading: the memory of 16-bit sound, the quality of 4-bit. `sfx_cache_kb` then holds as much as before in about a quarter of it. |
| `music_buffer_ms` | 1000 (PSP-1000: 500) | How much decoded music/speech is kept ready per stream (500–3000 ms). It's stored at the output rate (16 kHz on the PSP-1000), so 500 ms is 32 KB per stream instead of the old 256 KB. Raise it if music or cutscene speech stutters. |
| `malibu_crowd` | 1 | 1 = every dancer in the Malibu is drawn, as in the PC game. 0 = outside missions every second one is hidden (and can't be bumped into), which is faster in the club. |
| `ram_counter` | 0 | 1 = memory in use at the top left of the screen, in KB: `RAM` is the heap (in use / its size), `streaming` the streamed models (loaded / the budget); then `fps` (frames a second) and `CPU` (the clock the system reports, and the speed measured once a second). Updated 4 times a second. |
| `near_clip` | 1.25 | Camera near plane in metres (higher = less flicker far away). |
| `road_bias`, `decal_bias` | 6, 3 | Keep distant roads and ground details from flickering (0 = off). |
| `ground_fix` | 0 | Leave at 0. |
| `show_fps` | 1 | Timing lines in the log (only written while testing). |
| `chase_sounds` | 0 | 1 = lighter sounds while a police or emergency siren is near: only the nearest siren, no other traffic's engines, footsteps, people's voices (except the 3 nearest cops) or background loops. Your vehicle, police vehicles, the police radio, gunfire, crashes, explosions, mission speech and music stay. 0 = every sound as usual (the default: in tests it didn't make chases faster). |
| `chase_sound_limit` | 12 | At wanted level 2 and up, at most this many sounds at once (4-27): the most important and loudest, the way the game picks when all its channels are taken. 0 = no limit. |
| `dead_body_limit` | 12 | At most this many dead characters lying around on the main map: past it, random characters' bodies fade out the way the game fades old bodies (off screen first, then the ones dead longest). Characters made by the scripts (shop clerks, dancers, mission characters) count but are left for the scripts to remove; with more of them dead than the limit, random bodies fade as soon as they lie dead. Not in interiors, where random bodies fade anyway. Random bodies also fade after 20 s instead of VC's 30. 0 = no limit. |
| `crowd_mode` | 1 | 1 = with more than 16 characters about (the Malibu, riots), the other characters get a new pose every 2nd frame within 10 m of the camera, every 4th up to 20 m and every 6th past it: faster, their movement a little less smooth. Their animation still moves on every frame. 0 = off: every 2nd frame only past 30 m and every 4th past 60 m, as with fewer characters. |
| `car_occupants` | 20 | The people inside a closed car farther than this many metres aren't drawn, fading out over the last 6 m (the distance grows with a scope's zoom). Open-top cars, bikes, boats, your own vehicle and cutscenes keep them. 0 = always drawn. |
| `melee_lock` | 1 | 1 = lock-on with fists and melee weapons, as in San Andreas: hold R and Tommy locks onto the person nearest to where he faces (or where the stick points), up to 10 m away, and marks them. While R is held the camera keeps them in view, as when locked on with a gun; Tommy walks where the stick points and turns to them as an attack starts, and his punches and swings go to them first even with others about; and d-pad left / right move the lock to the next person on that side, as with guns (weapons don't change meanwhile). The lock is dropped when R is let go or the person is more than 14 m away, out of sight or in a car; it stays on them when they're killed, as with a gun (the d-pad moves it on). People don't react as to a gun. 0 = off (R does nothing with fists, as before). |
| `me_mixer` | 0 | 1 = the sound is mixed on the PSP's second CPU, the Media Engine, instead of the main one, which leaves the game more time a frame. MP3s are still decoded there too, the two take turns. A test: it restarts that CPU at start and runs the game's own code on it, checks that against the main CPU, and goes back to mixing on the main CPU when anything is wrong (the log's `second CPU:` lines say so). If the PSP freezes with it, set it back to 0. PSP-1000 and PSP-2000 (other models as far as their Media Engine is the same); a PS Vita has no second CPU and PPSSPP can't run the kernel module (`revcme.prx`, written next to `EBOOT.PBP`), there it changes nothing. |
| `me_bones` | 0 | 1 = the second CPU also makes the bone matrices of the characters in view, as ready GPU commands, while the main one draws the roads and buildings. For crowds (3 characters or more). The main CPU never waits for it: a character that isn't ready in time is done as before. The first 40 are compared with the main CPU's own; when anything is wrong it's switched off (the log's `second CPU:` lines) and the `PROF bones on the second CPU` line shows how many it did. Works with or without `me_mixer`, on the same PSPs, and is as much a test. Takes about 65 KB. |
| `me_poses` | 0 | 1 = the second CPU also works out the characters' poses from their animations, while the main one does the AI and collisions. The main one only keeps the animations' time and the walking, as for characters off screen. The player, anyone looking or aiming and anyone in a vehicle are posed on the main CPU as before. A pose that isn't ready when the character is drawn is left out for that frame. The first 40 are compared with the main CPU's own; when anything is wrong it's switched off (the log's `second CPU:` lines), and the `PROF poses on the second CPU` line shows how many were used. Works with or without the other two, and is as much a test. Takes about 30 KB. |
| `me_shadows` | 0 | 1 = the second CPU cuts the shadows of people and vehicles along the ground while the main one draws the scene. The main one lists the shadows and the buildings around them. A shadow that isn't ready when it's drawn is made on the main CPU, as without the setting. The first 40 are compared with the main CPU's own; when anything is wrong it's switched off (the log's `second CPU:` lines). `PROF shadows on the second CPU` shows how many were used. Takes about 45 KB. |
| `me_water` | 0 | 1 = wavy water near the camera, made on the second CPU: the waves of `detail_water`, which the PSP-1000 can't have otherwise. Without the env map shine that `car_reflections=1` adds to them. The main CPU only draws them; frames without waves ready have flat water. Takes about 55 KB. |
| `crash_log` | 0 | 1 = write `reVC_log.txt` (and `reVC_crash.txt` on a PSP) for crash reports, see below. 2 = every log line at once. |

If the game is slow, lower `min_draw_distance` first (300, then 200), then the densities.

## If the game crashes

Set `crash_log = 1` in `psp_settings.txt` and play to the crash again. The game then writes
`reVC_log.txt` next to `EBOOT.PBP` (from an ISO or CSO: in `PSP/SAVEDATA/REVC00001SYS`) (written every frame, so it survives the crash or the power
switch). On a real PSP a crash also shows a red screen and writes `reVC_crash.txt` with the
registers and the stack. Send both files with the report, and say which EBOOT (CI run) it was.

- **PPSSPP**: use `crash_log = 2` (every line written at once; costs next to nothing there).
  PPSSPP can't run the crash catcher, so there's no `reVC_crash.txt`: note the address PPSSPP
  shows (or find it in PPSSPP's own log, *Tools > Developer tools > Logging*) and send it with
  `reVC_log.txt`.
- `crash_log = 2` writes every log line at once on a PSP too (slower, nothing is lost).

To find the place in the code: get the `-elf` artifact of the same CI run (its build matches the
`code base:` line of the log) and run, with pspdev installed:

```
tools/crash2line.sh reVC_log.txt reVC reVC_crash.txt     # a PSP's report
tools/crash2line.sh reVC_log.txt reVC 0x08a1b2c4          # an address, e.g. from PPSSPP
```

## Building from source

```
# PSP toolchain: https://github.com/pspdev/pspdev
psp-cmake -S . -B build-psp -DCMAKE_BUILD_TYPE=Release
cmake --build build-psp                 # -> build-psp/src/EBOOT.PBP

# the converter (PC; for Windows build it with MinGW or Visual Studio)
cmake -S utils/pspconv -B build-pspconv
cmake --build build-pspconv --config Release
# -> pspconv (command line, Windows and Linux) and, on Windows, VCPSPConverter.exe (the window);
#    ship gamefiles/ next to them
```

The converter is in `utils/pspconv`: `conv.cpp` (the work), `animconv.cpp` (animations to ANPV,
the same bytes as `tools/animtool.cpp`), `colconv.cpp` (compact collision), `sfxconv.cpp` (`SFX.ADP`, with `src/audio/sfxadpcm.h`), `scmpatch.cpp` (the main.scm changes), `gui.cpp` (the
window) and `pspconv.cpp` (the command line).

The PSP code is mostly in `src/skel/psp` (platform, input, saves, cheat menu, GPS),
`src/audio/sampman_psp.cpp` (sound) and `vendor/librw/src/psp` (graphics). The tuning limits
are in `src/core/config.h`, section "Sony PSP". The XMB's icon, animated icon, background and
music are in `res/psp-art` (`ICON0.PNG` 144x80, `ICON1.PMF`, `PIC1.PNG` 480x272, `SND0.AT3`);
without that folder the build uses the plain pictures in `res/psp`. The converter's ISO/CSO
output copies all of them from the EBOOT into `PSP_GAME`.

### Host tests (PC, no game files)

```
tools/tests/anim/run.sh        # delta-compressed animations (both PSP builds)
tools/tests/converter/run.sh   # the converter on a pretend game folder (add main.scm and the
                               # expected result to check the script changes too)
tools/tests/textures/run.sh    # shared textures
PSPSDK_INC=$PSPDEV/psp/sdk/include tools/tests/vertices/run.sh   # 16 bit world vertices
tools/tests/sfxadpcm/run.sh     # 4-bit sound effects (sfx_adpcm)
tools/tests/streamrate/run.sh   # music rate conversion while decoding
tools/tests/skinbuild/run.sh    # skinned models made ready for the GE (same result, exact-size buffers)
tools/tests/colplane/run.sh     # collision planes in 8 bytes, against the float ones
```

`compact_vertices = 0` in `psp_settings.txt` (a testing aid, like `cpu_clip`) switches the 16 bit
world vertices off, to compare on the PSP.

PSP-1000: the fixed game data is measured while the game loads (the `memory: fixed game data
measured` line in the log) and the streaming gets what's left. In play the streaming budget then
follows the memory that's really free: every 2 s it goes up by up to 512 KB while streaming uses
most of it and the heap has room beyond the memory guard's 1.5 MB (and beyond what the sound cache
may still fill), up to 3 MB over the measured budget. When less than that is free, or an
allocation fails with less than that free, it goes down to what's loaded and no lower (unused
models are unloaded by the free-memory check, and the budget follows them down); after such a
failed allocation it doesn't go up for 10 s. An allocation that fails with enough memory free
(in pieces too small for it) leaves the budget as it is. The `memory: streaming budget` lines in the log show it. `fixed_data_kb = 7200` (testing aid) uses a fixed value instead, without the following;
7200 is the old estimate.

After `CLEAR_CUTSCENE`, `SET_AREA_VISIBLE` (entering or leaving an interior), a respawn (dying, busted) or a loaded save, for 5 s, the models the script lets go of (`unload_special_character`,
`mark_model_as_no_longer_needed`: the cutscene's characters, the yacht) are unloaded at the end
of the frame as soon as nothing uses them; let go of, they'd otherwise count as just used and go
last, after the streets. If the emergency reserve (512 KB, PSP-1000; 1 MB otherwise) is missing at
any point then, it's taken back, with 1 MB free besides it (the usual refill waits for that too);
after a cutscene only, with no room or piece that big yet, unused models go a batch a frame. The original game tidied memory up at that point (`CGame::DrasticTidyUpMemory`, which
moves everything together); with `malloc` that's an empty function. The log says how it went
(`emergency reserve refilled after ...` / `not refilled`, and `after ...: N models the script let
go of unloaded; still in use (kept): ...; cars, left to the car slots: ...`; after an area change
it says `after area N`).

After a cutscene ends and when you leave an interior, the streets are filled at once: as soon
as the area's people and car models are loaded again (or after 6 s), the game places, in one go,
the traffic the `ped_density` / `car_density` of `psp_settings.txt` want: random cars with a
driver (placed out of sight, as usual) and random people on foot (from 10 m away), instead of one
car or person now and then. Only those count: parked or empty cars and whatever the mission
script made (its cars and characters, shop clerks, dancers) don't fill the quota. The log says
what it found and added (`TRAFFIC streets refilled after ...`).

Inside interiors (any area but the main map: the Malibu, the mall, shops, clubs), a random
pedestrian or cop who dies fades away as soon as the death animation ends (about a second) and is
removed from the world, instead of lying there for 30 s; their memory comes back sooner and the
model can be unloaded. Dropped weapons and money stay. Characters the mission script made (shop
clerks, mission targets) are left as they were, and so is everyone on the streets.

PSP-1000: the streamer keeps 8 car models loaded for traffic (10 on the others), out of 24 car
slots; the other slots are for cars that can't be unloaded (mission cars, cars being driven). It
had 8 slots for 10 wanted models, so the list overflowed (`ASSERT AddToLoadedVehiclesList`) and a
loaded car model fell off it.

PSP-1000: the free-memory check (every 10 frames) unloads unused models only when less than 1 MB
is free (860 KB inside interiors, like the Malibu), and then up to 1.5 MB. It used to unload whenever less than 1.5 MB was free, which in
busy interiors (the Malibu with 37 people sat at 1.2-1.5 MB) unloaded and reloaded the same models
three times a second. When the free memory is cut up into small pieces (largest under 768 KB),
unused models are unloaded every second so the pieces join up; that stops for 30 s when it didn't
make the largest piece 32 KB bigger, or when a model it unloaded in the last 30 s is loaded again
(in the Malibu it kept unloading the club's outside walls, which came straight back and pushed out
the club's textures: `free memory in small pieces ... (didn't help: not unloading for 30 s)` and
`... came straight back after being unloaded` in the log). The log's `WHERE` lines also say how many characters are in the world and
how many are drawn a frame (on average and at most). A character within 30 m in front of the
camera that isn't drawn gets a `character not drawn` line with the reason (no model copy, invisible
flag, in a vehicle, judged off-screen, behind an occluder, or never looked at), again after 5 s if
it stays that way. It isn't checked while the screen is faded or a menu is up, nor in the first
second after.

Character animations: off-screen characters aren't posed (their animation time still runs).
Others are posed every 2nd frame past 30 m and every 4th past 60 m; in crowd mode (more than 16
characters in the world, like the Malibu) every 2nd frame within 10 m of the camera, every 4th up
to 20 m and every 6th past it. The player, and anyone looking or aiming (the head and arm turns are
added on top of the pose), are posed every frame. A skipped pose keeps last frame's skeleton and
only counts the animation's time; the next pose catches up with the key frames in one go and makes
the rotations (the costly part, sin/cos) of the last two only, not of every key frame passed. The
same goes for looking key frames up from the start of an animation (a character coming on screen).
A character whose pose was skipped and who hasn't moved or turned since keeps its skeleton too
(the bones' matrices, rebuilt every frame otherwise before drawing); anyone posed, moving, driving
or just shot is rebuilt. The log's `PROF process` line has the animations' time (`anims`) apart from `control`, and a
`PROF characters` line says how many were animated on screen a frame, how many posed and how many
skipped, how many skeletons were rebuilt and kept (and the time rebuilding), the share of frames in crowd mode, and the scene and GE wait times next to them.

Batch loads (a mission's `load_all_models_now`, loading a scene or a save, a cutscene's objects)
take the biggest file that's ready first, while the heap still has its big free pieces, instead of
the next file on the disc (the original order; seeking costs next to nothing on a memory stick).
Batches of 8 files or more get a `streaming: batch load` line in the log (files, biggest and
smallest, time, failed allocations). `batch_disc_order = 1` (testing aid) loads them in disc order
again, to compare.

PSP-1000 heap: 15,360 KB (it was 14,336 KB). The main thread's stack is 64 KB (its peak is 7 KB) and
192 KB plus a 256 KB piece above the stack stay outside the heap, for the other threads and the
system. The log's `memory outside the heap` line says how much of that is left, and a thread that
can't be created gets a `thread ...: can't be created` line.

When the heap runs short (an allocation fails, or free memory or its largest piece gets too small),
unused LOD models and LOD texture dictionaries (names starting with "LOD") are unloaded first, then
other unused models. The streaming budget's own making room is unchanged.

## Known limitations

- The game data must be converted with the converter (`VCPSPConverter.exe` or `pspconv`):
  unconverted PC data loads slowly and runs out of memory.
- Objects pop in instead of fading in (saves a lot of CPU).
- No full-motion videos.

## Follow the project

Instagram and YouTube: **@PSPNATIVEPORTS**: videos, news and the next ports.

## Credits

- **reVC / re3 team** — the reverse-engineered GTA Vice City source this port is built on.
- **librw** by aap — the RenderWare replacement, extended here with a PSP backend.
- **pspdev** — the PSP toolchain and SDK.
- **mcidclan** (m-c/d) — the way onto the PSP's Media Engine (`me_mixer`):
  [psp-media-engine-mist](https://github.com/mcidclan/psp-media-engine-mist) and
  [psp-media-engine-custom-core](https://github.com/mcidclan/psp-media-engine-custom-core), MIT license.
- GTA Vice City © Rockstar Games. This project is not affiliated with Rockstar Games or
  Take-Two Interactive. It contains no game data; you need to own the game.
