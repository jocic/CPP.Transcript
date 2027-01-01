# Transcript

Transcript is a proof-of-concept written in `C++20` that transcribes a recorded audio file using the newly released text-to-speech library of AI models from `Telegram`. The program loads a `.tzf` recognizer model and a `Silero VAD ONNX` model, decodes a WAVE (`.wav`) file, converts it to raw 16 kHz mono float PCM audio in memory, feeds it to the `TinyASR` library in 1-second chunks, and prints the recognized segments as JSON lines (or just the transcribed text with `-c` to copy to the clipboard). With `-a | --archive`, a `.txt` transcription is saved alongside the input WAV file; in live mode, both a timestamped `.txt` transcription and a `.wav` recording are saved. Live recordings are captured at the input device's native sample rate using the highest-precision format it supports (preferring 32-bit float) and archived as 32-bit IEEE float WAV; only the copy fed to tinyasr is downmixed and resampled to 16 kHz.

Supported WAVE input: RIFF/WAVE with 8/16/24/32-bit integer PCM or 32/64-bit IEEE float samples (including `WAVE_FORMAT_EXTENSIBLE`), any channel count and sample rate. Channels are downmixed to mono and resampled to 16 kHz — no external conversion tool is needed.

## Options

![Options](img/options.png)

## Example

```sh
# Transcribe a WAVE file (also writes sample.txt with -a):
arecord --format=S16_LE sample.wav
transcript -t -f sample.wav -l sr -F plaintext -a

# Live microphone transcription (press Ctrl+C to stop; -a saves transcript_*.txt and transcript_*.wav):
transcript -t -l sr -F plaintext -a
```

## Versioning Scheme

I use a 3-digit [Semantic Versioning](https://semver.org/spec/v2.0.0.html) identifier, for example 1.0.2. These digits have the following meaning:

*   The first digit (1) specifies the MAJOR version number.
*   The second digit (0) specifies the MINOR version number.
*   The third digit (2) specifies the PATCH version number.

## Requirements

- CMake 3.20+ and a C++20 compiler
- Threads (linked via `Threads::Threads`)
- PortAudio (`libportaudio`) for live microphone transcription; the repository includes a minimal `include/portaudio/portaudio.h` compat header, but the runtime library must be installed (on Fedora: `portaudio`; build headers if you prefer the system ones: `portaudio-devel`)
- Linux x86_64 — the bundled `libs/tinyasr/linux_x86_64.a` static library is built for this platform
- A working microphone input device for live mode (default PortAudio input device)
- Model files next to the binary at `dist/data/models/` (`silero_vad.onnx` and the `.tzf` model for the selected language); CMake copies `data/` into `dist/` automatically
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

