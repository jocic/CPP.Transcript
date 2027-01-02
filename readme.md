# Transcript

Transcript is a program written in `C++20` that transcribes a recorded audio file using the text-to-speech library of AI models `TinyASR` from `Telegram`. The program loads a `.tzf` recognizer model and a `Silero VAD ONNX` model, decodes a WAVE (`.wav`) file by converting it to raw 16 kHz mono float PCM audio in memory, feeds it to the `TinyASR` library in 1-second chunks, and prints the recognized segments in the desired format - JSON or TXT.

Supported WAVE input: RIFF/WAVE with 8/16/24/32-bit integer PCM or 32/64-bit IEEE float samples (including `WAVE_FORMAT_EXTENSIBLE`), any channel count and sample rate. Channels are downmixed to mono and resampled to 16 kHz — no external conversion tool is needed.

## Options

![Options](img/options.png)

## Example

```sh
# From WAV File

arecord --format=S16_LE sample.wav

transcript -t -f sample.wav -l sr

# From Microphone

transcript -t -l sr
```

## Versioning Scheme

I use a 3-digit [Semantic Versioning](https://semver.org/spec/v2.0.0.html) identifier, for example 1.0.2. These digits have the following meaning:

*   The first digit (1) specifies the MAJOR version number.
*   The second digit (0) specifies the MINOR version number.
*   The third digit (2) specifies the PATCH version number.

## Requirements

- PortAudio (`libportaudio`)

## Copyright & License

Copyright (C) 2027 Đorđe Jocić

Licensed under the Apache v2.0 license.

