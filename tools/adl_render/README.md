# adl_render

A PC-side test for the AdLib music player in `src/esp/components/opendune/port/adl_music.cpp`. It takes an `.ADL` file out of a Dune II PAK archive, plays one track and writes a 16-bit mono WAV.

## Build (MinGW / Linux gcc)

Run from the repository root:

```sh
C=src/esp/components/opendune
gcc -O2 -c $C/third_party/fmopl/fmopl.c -I$C/third_party/fmopl -o fmopl.o
g++ -O2 -std=c++17 -I$C/port -I$C/third_party/adplug -I$C/third_party/adplug_shim -I$C/third_party/fmopl \
    tools/adl_render/adl_render.cpp $C/port/adl_music.cpp fmopl.o -o adl_render
```

## Run

```sh
./adl_render gamesrc/SOUND.PAK DUNE1.ADL 2 30 dune1_track2.wav
```

The arguments are the PAK file, the ADL file name, the track number, the length in seconds, the output file and, optionally, the sample rate (default 22050). The tool prints the detected ADL version, the number of tracks and the peak level.

The WAV contains copyrighted game music: keep it local.
