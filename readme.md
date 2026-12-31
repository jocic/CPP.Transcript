# Transcript

Transcript is a proof-of-concept written in `C++20` that transcribes a recorded audio file using the newly released text-to-speech library of AI models from `Telegram`. The program loads a `.tzf` recognizer model and a `Silero VAD ONNX` model, decodes a WAVE (`.wav`) file, converts it to raw 16 kHz mono float PCM audio in memory, feeds it to the `TinyASR` library in 1-second chunks, and prints the recognized segments as JSON lines (or just the transcribed text with `-p`).

Supported WAVE input: RIFF/WAVE with 8/16/24/32-bit integer PCM or 32/64-bit IEEE float samples (including `WAVE_FORMAT_EXTENSIBLE`), any channel count and sample rate. Channels are downmixed to mono and resampled to 16 kHz — no external conversion tool is needed.

## Options

![Options](img/options.png)

## Example

```sh
arecord --format=S16_LE sample.wav

transcript -f sample.wav -l sr -F plaintext
```

## Versioning Scheme

I use a 3-digit [Semantic Versioning](https://semver.org/spec/v2.0.0.html) identifier, for example 1.0.2. These digits have the following meaning:

*   The first digit (1) specifies the MAJOR version number.
*   The second digit (0) specifies the MINOR version number.
*   The third digit (2) specifies the PATCH version number.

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

## Copyright & License

Copyright (C) 2027 Đorđe Jocić

Licensed under the Apache v2.0 license.

