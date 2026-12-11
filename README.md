# KLP Darkvave

An EBM and darkwave box for the M-VAVE FM-1.

Seven keys fire seven beats, each with its own drum pattern and 16th-note bassline. The twenty keys above play a
six-voice polyphonic lead over the top, through a tempo-synced delay and a reverb. Every beat, every bassline and
every patch can be edited on the device; nothing needs a computer.

Everything you hear is synthesised on the chip. There are no samples in the firmware: the wavetables are built at
boot from harmonic recipes, and the drums are synthesised voice by voice.

## The controls

| Control | Does |
|---|---|
| Keys 1-7 (F3-B3) | Pick a beat |
| Keys 8-27 | Play the lead, six notes at a time |
| PLAY | Start and stop the transport |
| EDIT | The patch editor: six pages of oscillator, filter, envelope and LFO |
| SEQ | The step sequencer for the playing beat, including its bassline |
| FX | Delay and reverb sends, delay time, feedback, reverb size and damping |
| SEL / ENV / REC / HOME (in SEQ) | Copy, paste, clear and revert a lane |
| OCT- / OCT+ | Move the lead an octave |
| SAVE | Keep the settings in flash |

A patch with glide runs as a mono lead with last-note priority; a patch without it plays polyphonically.

## Install

No FM-1 to hand? [Play it in your browser](https://kaikani.github.io/klp-darkvave/emu/) - the same firmware, compiled to WebAssembly. One page with every control on it: [cheat sheet (PDF)](app/docs/cheatsheet.pdf).

Download the `.fwsc` from [Releases](https://github.com/Kaikani/klp-darkvave/releases) and flash it with
[M-Flasher](https://github.com/jvitkauskas/m-flasher), or install it from The Firmware Hub.

The firmware identity is `FM-1_557` plus the version, which no other FM-1 firmware uses.

## Build

The engine is [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal, with `felucca-bsp` inside
it; both are carried in `base/` in this repository, so there is nothing else to fetch:

    git clone https://github.com/Kaikani/klp-darkvave
    cd klp-darkvave
    ./build.sh --release 0.15

It needs the JieLi `pi32v2` toolchain in `$JIELI_TOOLCHAIN` and the AC79 SDK in `$AC79_SDK`; fm1-base's README
covers both. `./build.sh` on its own makes a development build, and `base/tools/build.py app --host` builds the
host simulator, which runs `app/tests/basic.txt`.

## Licence

MPL-2.0. Built on fm1-base and felucca-bsp, both MPL-2.0, from Felucca by Leo Kuroshita (Hugelton Instruments).
