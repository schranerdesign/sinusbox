# Sinusbox

A self-evolving groovebox for the Anbernic RG35XX Plus (Knulli). Hypnotic dub techno,
glitch, modular and chip sounds. There is no step grid: every track has a generative
sequencer, and you shape it with Elektron-style macro "encoders" on the shoulder buttons.

## Tracks and engines

Six tracks, always in this order: 1 BASS, 2 KICK, 3 HAT, 4 PERC, 5 CHORD, 6 CHORD.
Each track picks its synthesis on the ENGINE page:

| Engine | Character |
|--------|-----------|
| KICK   | sine with pitch sweep, click, drive |
| METAL  | six detuned squares plus noise, high-pass |
| PERC   | tuned body with pitch sweep plus noise burst, band-pass |
| VA     | sine/saw/pulse morph, sub, resonant low-pass with envelope |
| FM     | two-operator FM, ratio and index |
| WTABLE | 8-frame morphing wavetable, envelope sweeps the position |
| PLUCK  | Karplus-Strong string |
| CHIP   | pulse with duty, 4-bit steps and fast arpeggio |

Melodic engines can play chords (MIN7, MIN9, MIN11, SUS4, MINOR, FIFTH); drum engines
have a per-track crush instead. Every track has two LFOs (rate synced to the tempo,
bipolar depth, a destination and six shapes) and its own delay and reverb send.

## Scenes

A song holds two scenes, A and B, each with its own sounds, sequences, locks and effects.
SELECT + left/right switches the scene you see and edit; the playing one keeps running.
A launches the scene you are editing at the next bar. SELECT + L1 copies the playing scene
into the one you are editing.

## Sequencer modes (one per track)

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
| hold L1 / L2 / R1 / R2 + D-pad | Q / W / E / R + arrows | the 8 encoders: up/down turns the upper one, left/right the lower one |
| hold B + encoder | Z | parameter lock on the steps that play while you turn |
| hold X (+ D-pad for length) | S | glitch beat-repeat: up 1/16, right 1/32, left 1/8, down 1/4 |
| Y | A | impulse: new register and small random moves |
| SELECT + Y | Backspace + A | rewild: throw the track much further |
| SELECT + X | Backspace + S | switch the sound view: scope, orbit, trail |
| SELECT + A | Backspace + X | solo track |
| SELECT + B | Backspace + Z | clear the track's locks |
| SELECT + up/down | Backspace + up/down | tempo +-1 |
| SELECT + left/right | Backspace + left/right | view and edit the other scene |
| A (other scene) | X | launch it at the next bar |
| SELECT + L1 | Backspace + Q | copy the playing scene into the edited one |
| SELECT + START | Backspace + Enter | save the open song |
| MENU | Esc / Tab | projects and songs |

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

Device (podman or docker, with qemu binfmt for arm64):

    tools/build-device.sh

Browser (Emscripten in a container, output in `dist-web/`):

    tools/build-web.sh

Then copy `dist/Sinusbox.sh` and the folder `dist/sinusbox/` to `/userdata/roms/ports/`
on the SD card (on the card: `roms/ports/`).

Test helpers: `sinusbox --render out.wav SECONDS [TRACK]` and `sinusbox --screenshot out.bmp [PAGE]`.

Font: Terminus (SIL Open Font License 1.1), converted with `tools/psf2h.py`.
