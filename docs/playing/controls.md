# Controls

[← Docs](../README.md)

These are the default keys. You can change any of them in **Esc → CONTROLS**:

- Every action has two key slots. Click one, then press the key or mouse button you want (Esc leaves it as it was).
- Right click a slot to empty it. **RESET TO DEFAULTS** puts them all back.
- A key shared by two actions is shown in red; point at it to see which.
- Keys are saved straight away to `hiili-keys.txt` in the working directory (one line per action, e.g. `interact E -`).
- Hints on screen always name the key as it is now, on your keyboard's own layout (an AZERTY player sees Z, Q, S, D for moving).
- Shift and Ctrl work on either side. Esc, and the keys menus use by themselves (arrows, Enter, Backspace, typing), can't be rebound.

## Moving

| Input | Action |
| --- | --- |
| W / A / S / D | Move forward / left / back / right (relative to where the camera looks) |
| Space | Jump, about 1.2 m (swim up in water) |
| Left Ctrl | Crouch: lower, slower, won't walk off edges; fits under ~1.5 m |
| Shift while moving | Sprint (~1.6× forward) |
| Left Alt | Roll the way you are moving (straight ahead with no key held): about 4 m and low enough for a 1.5 m gap. Once every ~2 s |
| Ctrl + Space while moving | Leap: a long, low dive of about 5.5 m (with no movement key, a crouched jump) |
| Ctrl while sprinting | Slide feet first, about 4.7 m, low enough for a 1.5 m gap. Space early in the slide springs into a leap |
| Hold right mouse button | Look around |
| V | Switch between third and first person |
| Ctrl + mouse wheel | Zoom the third-person camera |
| Esc | Release the mouse; press again for the menu |

In first person your own body is hidden. Instead your arm, in your shirt and skin colours, holds the selected item low on the right, swaying as you walk and swinging when you dig, chop or place something.

## Hotbar and hands

There is no separate build mode. What you hold on the hotbar decides what the mouse does, and everything else keeps working at the same time. See [Building](building.md) for placing pieces.

| Input | Action |
| --- | --- |
| 1–9, mouse wheel | Select a hotbar slot |
| Mouse | Aim. A building piece shows a preview (green: can place, red: not allowed). The empty hand highlights what a right click would pick up (orange); the axe highlights a wooden piece it would cut |
| Left click | Use what you hold: dig, chop, place, strike, shoot, eat... |
| Short right click (under 0.3 s, without turning) | The item's second action: pick up, put soil back, pour one bucketful... |
| R / Shift+R | Rotate the piece 15° / back |
| Z / C | Make the dump pile smaller / larger (radius 0.2–3 m) |
| X or Delete | Remove the placed object you aim at |
| E | Use what you aim at: a chest, a door, a crafting table, a seat or bed, a boat, an animal to ride, a person to talk to. With nothing in reach and no table carried, opens hand crafting |
| F | Pick up the nearest dropped item within 2.5 m, or loot what a dead animal dropped |
| I | Inventory |
| G | Spell book (choose what your staff casts) |
| O | Quest list (Enter tracks one, X drops one) |
| Q or middle mouse button (hold) | Raise your shield |
| M | Mute |

### The default hotbar

| Slot | Item | Left click | Short right click |
| --- | --- | --- | --- |
| 1 | Empty hand | – | Pick up the placed object you aim at (a wooden piece needs the axe) |
| 2 | Crafting table | Place it. You start with one | |
| 3–5 | Empty | | |
| 6 | Shovel | Dig soil and clay (hold to keep digging) | Put soil back where you aim (hold still to keep putting) |
| 7 | Pickaxe | Break rock, or anything else in smaller bites | Set stone where you aim |
| 8 | Axe | Chop the tree you aim at, or a wooden piece | |
| 9 | Bucket | Scoop water (an iron bucket also scoops lava); aimed at the ground, pour | Pour one bucketful |

### The inventory (I)

- Click to move stacks; right click takes half / one.
- Put a stack on the hotbar and select it: left click puts it down, right click dumps a pile.
- **Delete** (or X) on a stack destroys it for good, after a second press to confirm.
- Click outside the windows with a stack on the mouse to drop it at your feet (right click drops one). Dropped items stay for anyone for 10 minutes.
- The armour slots are left of the bag, with the shield slot under them.

## Combat

| Input | Action |
| --- | --- |
| Left click | Strike with what you hold (a sword, a tool, your fist) |
| F1 (sword) | Lunge |
| F2 (sword) | Whirl round, striking everyone near |
| F3 (sword) | Heavy blow |
| F4 (sword) | Guard: hits take a quarter and throw the striker back |
| Hold left button (bow) | Draw; let go to shoot. A full draw takes about a second |
| Hold Q (shield) | Block hits and arrows from the front; you walk slower and can't attack |

Aiming the bow: when you start drawing, the view turns to the cursor. From then on the mouse turns the view and the arrow flies to the crosshair. The view zooms in a little, a dotted arc shows the arrow's real flight and a marker shows where it lands. In third person the camera moves over your right shoulder.

Nobody can be hurt inside a [land parcel](land-parcels.md).

## Recording video

**Esc → RECORD VIDEO** records the game to `recordings/Hiili-<date>_<time>.mp4` in the working directory (so `build/recordings/` when run from the build folder): H.264 at 60 fps, at the window's size times the render scale. **Esc → STOP RECORDING** ends it, and so does quitting (the file is finished before the game closes).

- The window title shows `REC` and the time while recording.
- Recording pauses while the menu is open, so the menu never appears in the video.
- The HUD is recorded as on your screen. **Options → Display → HUD IN VIDEO OFF** leaves it out (your hands and tools stay in).
- Changing the window size or render scale ends the recording.

Recording needs [ffmpeg](https://ffmpeg.org/) (Windows: `winget install Gyan.FFmpeg`), found next to the game (`ffmpeg.exe` or `ffmpeg/bin/ffmpeg.exe`) or on the PATH. It encodes on the graphics card when it can (NVIDIA NVENC, AMD AMF or Intel Quick Sync, tried in that order), otherwise on the CPU (x264). Encoding runs on its own thread: if it falls behind, frames are dropped (the console says how many) rather than slowing the game. If the game draws under 60 fps, frames repeat so the video still runs in real time.
