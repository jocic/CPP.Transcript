#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace transcript {

// Reads a RIFF/WAVE file (8/16/24/32-bit integer PCM or 32/64-bit IEEE float,
// mono or multichannel, any sample rate), downmixes it to mono, and converts it
// to 16 kHz float32 PCM in [-1, 1] for tinyasr.
// Throws transcript::Error on invalid or unsupported files.
std::vector<float> read_wave(const std::filesystem::path& path);

// Writes mono float32 PCM in [-1, 1] as a 16-bit PCM RIFF/WAVE file.
// Throws transcript::Error on failure.
void write_wave(const std::filesystem::path& path,
                std::span<const float> pcm,
                std::uint32_t sample_rate = 16000);

}  // namespace transcript
