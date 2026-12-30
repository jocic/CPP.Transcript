# Transcript

TinyASR test: a small C++20 command-line program that transcribes a recorded audio file using the bundled [tinyasr](libs/tinyasr/include/tinyasr.h) on-device speech recognition library.

The program loads a `.tzf` recognizer model and a Silero VAD ONNX model, reads raw 16 kHz mono float PCM audio, feeds it to tinyasr in 1-second chunks, and prints the recognized segments as JSON lines.

## Requirements

- CMake 3.20+ and a C++20 compiler
- Threads (linked via `Threads::Threads`)
- Linux x86_64 — the bundled `libs/tinyasr/linux_x86_64.a` static library is built for this platform
- Optional, for the sample workflow: `arecord` (ALSA), `ffmpeg`, and `jq`

## Project layout

| Path | Description |
| --- | --- |
| `CMakeLists.txt` | CMake build; imports the bundled tinyasr static library and places the executable in `dist/` |
| `src/main.cpp` | C++20 implementation of the CLI |
| `libs/tinyasr/include/` | `tinyasr.h` and `tinylid.h` (library API and language identification) |
| `libs/tinyasr/linux_x86_64.a` | Prebuilt tinyasr static library |
| `data/models/` | Recognizer model(s) (`.tzf`) |
| `data/silero_vad.onnx` | Silero VAD model (v5/v6) |
| `data/samples/` | Sample WAV and converted 16 kHz mono float audio |
| `dist/` | Build output directory (`dist/transcript`) |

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

## Usage

```sh
dist/transcript <model.tzf> <silero_vad.onnx> <audio_16k_mono.f32> [lang]
```

| Argument | Description |
| --- | --- |
| `<model.tzf>` | tinyasr recognizer model file |
| `<silero_vad.onnx>` | Silero VAD model file (v5 or v6) |
| `<audio_16k_mono.f32>` | Raw PCM audio: mono float32 (little-endian), 16 kHz, samples in `[-1, 1]` |
| `[lang]` | Single language code to recognize, e.g. `sr`; defaults to `sr` |

Recognition takes exactly one language that the model supports — not a comma-separated list. See `tinyasr_lang()` in `libs/tinyasr/include/tinyasr.h` for the codes a model declares, and `tinylid_detect()` in `tinylid.h` if you need to detect the language first.

Output starts with an informational line:

```
tinyasr version: 10
```

followed by one JSON array per line of `{"text", "start", "end"}` segments, with `start` and `end` in seconds. Strip the version line before piping into a JSON tool such as `jq`.

## Sample

Record audio (16-bit PCM WAV), then convert it to the 16 kHz mono float32 format tinyasr expects:

```sh
arecord --format=S16_LE sample.wav

ffmpeg -i sample.wav -f f32le -acodec pcm_f32le -ac 1 -ar 16000 sample_16k_mono.f32
```

## Transcript

Run the transcription with the bundled model, VAD, and sample audio:

```sh
dist/transcript data/models/bg-sr-hr-bs-sl-mk.tzf data/silero_vad.onnx \
    data/samples/serbian_16k_mono.f32 sr > transcript.json
```

Extract the plain text from the JSON segments (skipping the `tinyasr version` header):

```sh
tail -n +2 transcript.json | jq -r '[.[].text] | join(" ")'
```

## Troubleshooting

- `Usage: ...` — fewer than three input paths were given.
- `Failed to read input files.` — one of the paths is missing, unreadable, or empty.
- `tinyasr_load failed: ...` — the model or VAD file is corrupted or incompatible with this tinyasr version.
- `tinyasr_file_new failed: ...` — the requested language is not supported by the loaded model; check the codes in the model or try another `[lang]` value.
- CMake error `No bundled tinyasr library for ...` — only Linux x86_64 is supported by the prebuilt archive in `libs/tinyasr/`.

For full API details, see [libs/tinyasr/include/tinyasr.h](libs/tinyasr/include/tinyasr.h).
