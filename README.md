# Sinusbox

A self-evolving groovebox for the Anbernic RG35XX Plus (Knulli). Hypnotic dub techno,
glitch, modular and chip sounds. There is no step grid: every track has a generative
sequencer, and you shape it with Elektron-style macro "encoders" on the shoulder buttons.

## Tracks

| # | Voice | Character |
|---|-------|-----------|
| 1 | KICK  | sine with pitch sweep, click, drive |
| 2 | HAT   | metallic squares plus noise, high-pass, sample-rate decimation |
| 3 | BASS  | sine/saw/pulse morph, sub, resonant low-pass with envelope |
| 4 | CHORD | four-voice dub chord stab (min7, min9, min11, sus4, minor, fifth) |
| 5 | BLIP  | two-operator FM, modular bleeps |

## Sequencer modes (one per track)

- **EUCLID**: hits spread evenly over the length, rotation.
- **TURING**: a looping shift register; MUTATE flips bits, so the loop slowly changes.
- **LOGIC**: two Euclidean rhythms (A over LENGTH, B over LENGTH-1) combined with AND/OR/XOR/NAND/A-B. The phase drift makes long patterns.
- **CHAOS**: logistic map, reset every cycle from SEED, so chaos loops too.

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
| D-pad left/right | arrows | select page (SOUND, SEQUENCE, ENVELOPE, EFFECTS) |
| hold L1 / L2 / R1 / R2 + D-pad | Q / W / E / R + arrows | the 8 encoders: up/down turns the upper one, left/right the lower one |
| hold B + encoder | Z | parameter lock on the steps that play while you turn |
| hold X (+ D-pad for length) | S | glitch beat-repeat: up 1/16, right 1/32, left 1/8, down 1/4 |
| Y | A | impulse: new register and small random moves |
| SELECT + Y | Backspace + A | rewild: throw the track much further |
| SELECT + X | Backspace + S | switch the sound view: scope, orbit, trail |
| SELECT + A | Backspace + X | solo track |
| SELECT + B | Backspace + Z | clear the track's locks |
| SELECT + up/down, left/right | Backspace + arrows | tempo +-1, +-0.1 |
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
