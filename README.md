# Sinusbox

![Sinusbox](art/marquee.png)

A self-evolving groovebox for handhelds, made for the Anbernic RG35XX Plus (Knulli).
Hypnotic dub techno, dreamy space pads, glitch, modular and chip sounds. There is no step grid: every track has a generative
sequencer, and you shape it with Elektron-style macro "encoders" on the shoulder buttons.

![Screen](art/screen.png)

## Install on Knulli

Download `Sinusbox-knulli.zip` from the latest release and unpack it into `roms/ports/`
on the SD card (the SHARE partition), so you get `roms/ports/Sinusbox.sh` and the folder
`roms/ports/sinusbox/`. It then shows up under Ports.

The release also has artwork for the ports list in `images/`. To show it, add these lines to
the Sinusbox entry (`<path>./Sinusbox.sh</path>`) in `roms/ports/gamelist.xml`, or create the
entry if Knulli has not yet written one, then run Update Gamelists:

    <image>./images/sinusbox-image.png</image>
    <marquee>./images/sinusbox-marquee.png</marquee>
    <thumbnail>./images/sinusbox-cover.png</thumbnail>

## Other handhelds (PortMaster)

`Sinusbox-portmaster.zip` is for arm64 Linux handhelds with PortMaster: ArkOS, ROCKNIX,
muOS, Knulli, CrossMix and other firmwares. Either put the zip into PortMaster's
`autoinstall` folder and open PortMaster, or unpack it into the ports folder of your firmware.
PortMaster supplies the button layout for each device.

The screen is drawn at 640x480 and scaled sharply to any display, keeping its 4:3 shape:
pixel-exact on 640x480 and 1280x960, with borders on 720x480 and 720x720, and evenly sharp on
1024x768. The binary needs only glibc 2.27 and SDL2, so old and new firmwares both run it.

| Device | Screen | Status |
|--------|--------|--------|
| Anbernic RG35XX Plus (Knulli) | 640x480 | tested |
| RG35XX H / SP / 2024, RG40XX H / V, RG28XX, RG353 / RG503 series | 640x480 | should run, untested |
| RG34XX series | 720x480 | should run, untested (borders left and right) |
| RG CubeXX | 720x720 | should run, untested (borders top and bottom) |
| TrimUI Brick | 1024x768 | should run, untested |

Not covered: Anbernic's Android devices and the original 32-bit RG35XX (2023).
On a device that runs it, MENU opens the library (where QUIT SINUSBOX is).
Reports of what works and what does not are welcome as GitHub issues.

## Tracks and engines

Eight tracks; each one picks its synthesis on the ENGINE page. The macros are named after
what they do in that engine:

| Engine   | Character | Macros |
|----------|-----------|--------|
| BASSLINE | round dub bass: sine, triangle, soft saw, sub | FILTER RESO SHAPE GLIDE WARMTH SUB |
| ACID     | 303-style: saw into an 18 dB resonant filter with its own decay envelope | CUTOFF RESO ENVMOD DECAY DIST ACCENT (GATE on the envelope page becomes SLIDE) |
| KICK     | sine with pitch sweep, click, drive | TONE RESO PUNCH SWEEP DRIVE CRUSH |
| BASSKICK | tuned kick with a long tonal tail, follows the song's key | TONE CLICK PUNCH SWEEP DRIVE TAIL |
| SNARE    | two drum-head tones with a pitch drop, plus noise wires | TONE RESO SNAPPY BODY DRIVE CRUSH |
| CLAP     | three noise bursts and a short room | TONE RESO SPREAD ROOM DRIVE CRUSH |
| HIHAT    | six squares at the classic analog ratios plus noise | TONE RESO METAL OPEN DRIVE CRUSH |
| METAL    | six detuned squares plus noise, high-pass | CUTOFF RESO NOISE SPREAD DRIVE CRUSH |
| RIM      | two short high tones and a click | TONE RESO CLICK WOOD DRIVE CRUSH |
| TOM      | falling sine with some skin noise | TONE RESO SKIN BEND DRIVE CRUSH |
| PERC     | tuned body with pitch sweep plus noise burst | CUTOFF RESO NOISE SWEEP DRIVE CRUSH |
| COWBELL  | two detuned squares, band-passed | TONE RESO DETUNE CLANG DRIVE CRUSH |
| SHAKER   | grainy noise with a swelling start | TONE RESO GRAIN SWISH DRIVE CRUSH |
| ZAP      | a sine thrown down from very high | TONE RESO DEPTH SPEED DRIVE CRUSH |
| HAZE     | two detuned saws per note that slowly drift out of tune | CUTOFF RESO DETUNE DRIFT DRIVE CHORD |
| CLOUD    | sine grains around the chord, scattered over octaves | CUTOFF RESO DENSITY SPRAY GRAIN CHORD |
| GLASS    | three ringing modes per note, harmonic to bell-like | TONE RESO INHARM RING DRIVE CHORD |
| AIR      | noise through resonant bands at the chord notes: wind and whistles | CUTOFF RESO SWEEP GUST DRIVE CHORD |
| VA       | sine/saw/pulse morph, sub, filter envelope | CUTOFF RESO WAVE F.ENV DRIVE CHORD |
| FM       | two-operator FM | CUTOFF RESO INDEX RATIO DRIVE CHORD |
| WTABLE   | 8-frame morphing wavetable | CUTOFF RESO WAVE W.ENV DRIVE CHORD |
| PLUCK    | Karplus-Strong string | CUTOFF RESO BRIGHT RING DRIVE CHORD |
| CHIP     | pulse with duty, 4-bit steps, fast arpeggio | CUTOFF RESO DUTY ARP DRIVE CHORD |

Every track has two LFOs, an arpeggiator and its own delay and reverb send.
An acid track shows a smiley. The ENVELOPE page draws the amplitude envelope as a curve.
A muted track is struck through. Every engine has its own small picture next to the track name.

## Arpeggiator

The ARP page takes each note the sequencer plays and spreads it over a chord. The chord is
snapped to the song's scale, so it stays in key.

- MODE: OFF, UP, DOWN, UP-DOWN, RANDOM, CONVERGE (outside in), PINKY (top note between every step), THUMB (bottom note between every step)
- RATE, CHORD (TRIAD, 7TH, 9TH, SUS4, 6TH, 5TH, OCTAVE, CLUSTER), OCTAVES (1-4)
- GATE (note length), NOTES (how many notes per trigger, or ENDLESS until the next one), SKIP (rests), ACCENT

## Step edit

A on a track opens step edit: left/right move along the steps, up/down change the page,
shoulder + D-pad locks a value on that step (ENGINE, ENVELOPE and the sends), B clears the
step, A closes it. Steps with a lock are marked yellow.

## Scenes

A song holds two scenes, A and B, each with its own sounds, sequences, locks and effects.
SELECT + left/right switches the scene you see and edit; the playing one keeps running.
SELECT + A launches the scene you are editing at the next bar. SELECT + L1 copies the playing scene
into the one you are editing.

## Sequencer modes (one per track)

Each track runs 1 to 64 steps (LENGTH), shown as up to four pages of 16; the marks at the right edge of a row show the pages.

- **EUCLID**: hits spread evenly over the length, rotation.
- **TURING**: a looping shift register; MUTATE flips bits, so the loop slowly changes.
- **LOGIC**: two Euclidean rhythms (A over LENGTH, B over LENGTH-1) combined with AND/OR/XOR/NAND/A-B. The phase drift makes long patterns.
- **CHAOS**: logistic map, reset every cycle from SEED, so chaos loops too.
- **CARTES**: a 4x4 grid of cells (cartesian sequencer). X moves every step, Y every N steps, along a path (FORWARD, PINGPONG, DIAGONAL, DRUNK). Each cell has its own gate and pitch.

On every track: RATCHET (note repeats), RANGE (melody span, snapped to the scale), RATE.

**Self-evolution:** EVOLVE and SPEED (envelope page) bend the sound slowly. At the end of
each cycle they may also change the pattern a little (hits, rotation, mutation). Set EVOLVE to 0
to freeze a track.

## Controls

| Device | PC keyboard | Action |
|--------|-------------|--------|
| START | Enter / Space | play / stop |
| SELECT (tap) | Backspace | mute track |
| D-pad up/down | arrows | select track |
| D-pad left/right | arrows | select page (ENGINE, SEQUENCE, ENVELOPE, LFO, EFFECTS, MASTER) |
| hold L1 / L2 / R2 / R1 + D-pad | Q / W / E / R + arrows | the 8 encoders, in screen columns from the left: up/down turns the upper one, left/right the lower one |
| hold B + encoder | Z | parameter lock on the steps that play while you turn |
| hold X (+ D-pad for length) | S | glitch beat-repeat: up 1/16, right 1/32, left 1/8, down 1/4 |
| Y | A | impulse: new register and small random moves |
| SELECT + Y | Backspace + A | rewild: throw the track much further |
| SELECT + A | Backspace + X | solo track |
| SELECT + B | Backspace + Z | clear the track's locks |
| SELECT + up/down | Backspace + up/down | tempo +-1 |
| SELECT + left/right | Backspace + left/right | view and edit the other scene |
| SELECT + A (other scene) | Backspace + X | launch it at the next bar |
| A | X | step edit on/off |
| SELECT + L1 | Backspace + Q | copy the playing scene into the edited one |
| SELECT + START | Backspace + Enter | save the open song |
| MENU | Esc / Tab | projects and songs |

## Scatter

Tap Y for an impulse. Hold Y to scatter the last bar, and press the D-pad while holding it to pick the kind:
up STUTTER (the last 1/16 repeated and gated), right REVERSE (the last beat backwards),
down SLOW (the last 1/8 at half speed), left SHUFFLE (the last half bar in a new order).
Releasing Y lets the music run on. X stays the glitch repeat.

Song files are version 5 and also store each engine by name, so adding engines never shifts old songs.

## Projects and songs

MENU opens the library: projects, and inside each project its songs. A opens a project or
loads a song, Y shows options (rename, delete, save the current state over a song), B goes back.
Names are typed Elektron-style on a letter grid: D-pad moves, A types, B deletes, START confirms.
The live state is kept in `work.proj` and restored at start. Songs are only written when you save.

Files: `<data>/projects/<PROJECT>/<SONG>.song`. Data dir: `$SINUSBOX_DATA`, on PC
`~/.local/share/sinusbox`, on the device `roms/ports/sinusbox/data`, in the browser IndexedDB.

## Build

PC (SDL2 needed):

    cmake -S . -B build && cmake --build build
    ./build/sinusbox

Handhelds (podman or docker, with qemu binfmt for arm64; builds in Debian buster for an old glibc):

    tools/build-device.sh
    tools/package.sh        # release/Sinusbox-knulli.zip and release/Sinusbox-portmaster.zip

Browser (Emscripten in a container, output in `dist-web/`):

    tools/build-web.sh

Then copy `dist/Sinusbox.sh` and the folder `dist/sinusbox/` to `/userdata/roms/ports/`
on the SD card (on the card: `roms/ports/`).

Test helpers: `sinusbox --render out.wav SECONDS [TRACK]` and `sinusbox --screenshot out.bmp [PAGE]`.

Artwork for the ports list: `python3 tools/make-art.py` (writes `art/`).
The SILVESTER example song: `tools/song-silvester.cpp`.

## Credits and license

Made by Marlon.

Code: MIT license, see `LICENSE`. The pixel font is Terminus Bold 8x16 by Dimitar Zhekov,
under the SIL Open Font License 1.1, converted to `src/font.h` with `tools/psf2h.py`.
