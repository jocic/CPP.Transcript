# Transcript

Transcript is a proof-of-concept written in `C++20` that transcribes a recorded audio file using the newly released text-to-speech library of AI models from `Telegram`. The program loads a `.tzf` recognizer model and a `Silero VAD ONNX` model, reads raw 16 kHz mono float PCM audio, feeds it to the `TinyASR` library in 1-second chunks, and prints the recognized segments as JSON lines.

## Options

![Options](img/options.png)

## Example

```sh
arecord --format=S16_LE sample.wav

ffmpeg -i sample.wav -f f32le -acodec pcm_f32le -ac 1 -ar 16000 sample_16k_mono.f32

transcript -f sample_16k_mono.f32 -l sr
```

## Requirements

- CMake 3.20+ and a C++20 compiler
- Threads (linked via `Threads::Threads`)
- Linux x86_64 — the bundled `libs/tinyasr/linux_x86_64.a` static library is built for this platform
- Optional, for the sample workflow: `arecord` (ALSA), `ffmpeg`, and `jq`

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
