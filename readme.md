# Transcript

Transcript is a proof-of-concept written in `C++20` that transcribes a recorded audio file using the newly released text-to-speech library of AI models from `Telegram`. The program loads a `.tzf` recognizer model and a `Silero VAD ONNX` model, decodes a WAVE (`.wav`) file, converts it to raw 16 kHz mono float PCM audio in memory, feeds it to the `TinyASR` library in 1-second chunks, and prints the recognized segments as JSON lines (or just the transcribed text with `-p`).

Supported WAVE input: RIFF/WAVE with 8/16/24/32-bit integer PCM or 32/64-bit IEEE float samples (including `WAVE_FORMAT_EXTENSIBLE`), any channel count and sample rate. Channels are downmixed to mono and resampled to 16 kHz — no external conversion tool is needed.

## Options

![Options](img/options.png)

## Example

```sh
arecord --format=S16_LE sample.wav

transcript -t -f sample.wav -l sr

# Or print just the transcribed text:
transcript -p -f sample.wav -l sr
```

## Requirements

- CMake 3.20+ and a C++20 compiler
- Threads (linked via `Threads::Threads`)
- Linux x86_64 — the bundled `libs/tinyasr/linux_x86_64.a` static library is built for this platform
- Optional, for the sample workflow: `arecord` (ALSA)

## Build

Out-of-source build (recommended):

```sh
cmake -S . -B build
cmake --build build
```

An in-source build also works:

```sh
cmake .
make
```

In both cases the executable is written to `dist/transcript` (set by `CMAKE_RUNTIME_OUTPUT_DIRECTORY` in `CMakeLists.txt`).
