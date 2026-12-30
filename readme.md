# Transcript 

TinyASR test.

## Sample

arecord --format=S16_LE sample.wav

ffmpeg -i sample.wav -f f32le -acodec pcm_f32le -ac 1 -ar 16000 sample_16k_mono.f32

## Transcript

transcript data/models/serbian.tzf data/silero_vad.onnx sample_16k_mono.f32 > transcript.json

cat transcript.json | jq -r '[.[].text] | join(" ")'
