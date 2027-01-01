#include <transcript/wave.hpp>

#include <transcript/tinyasr.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace transcript {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTargetRate = 16000.0;
constexpr int kPhaseSteps = 512;

std::uint16_t le16(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(b[off]) |
        (static_cast<std::uint16_t>(b[off + 1]) << 8));
}

std::uint32_t le32(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint32_t>(b[off]) |
           (static_cast<std::uint32_t>(b[off + 1]) << 8) |
           (static_cast<std::uint32_t>(b[off + 2]) << 16) |
           (static_cast<std::uint32_t>(b[off + 3]) << 24);
}

std::uint64_t le64(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint64_t>(le32(b, off)) |
           (static_cast<std::uint64_t>(le32(b, off + 4)) << 32);
}

float sample_from_bytes(std::span<const std::uint8_t> b, std::size_t off,
                        std::uint16_t format, int bytes_per_sample, int bits) {
    if (format == 1) {  // Integer PCM (little-endian, signed except 8-bit)
        switch (bytes_per_sample) {
            case 1:
                return (static_cast<float>(b[off]) - 128.0f) / 128.0f;
            case 2:
                return static_cast<float>(static_cast<std::int16_t>(le16(b, off))) / 32768.0f;
            case 3: {
                std::int32_t v = static_cast<std::int32_t>(b[off]) |
                                 (static_cast<std::int32_t>(b[off + 1]) << 8) |
                                 (static_cast<std::int32_t>(b[off + 2]) << 16);
                if (v & 0x800000) v |= ~0xFFFFFF;
                return static_cast<float>(v) / 8388608.0f;
            }
            case 4:
                return static_cast<float>(static_cast<std::int32_t>(le32(b, off))) /
                       2147483648.0f;
            default:
                break;
        }
    } else if (format == 3) {  // IEEE float
        if (bits == 32) {
            const std::uint32_t raw = le32(b, off);
            float v = 0.0f;
            std::memcpy(&v, &raw, sizeof(v));
            return std::clamp(v, -1.0f, 1.0f);
        }
        if (bits == 64) {
            const std::uint64_t raw = le64(b, off);
            double v = 0.0;
            std::memcpy(&v, &raw, sizeof(v));
            return static_cast<float>(std::clamp(v, -1.0, 1.0));
        }
    }
    throw Error("Unsupported WAVE sample format");
}

std::vector<float> resample_to_16k(const std::vector<float>& mono, std::uint32_t src_rate) {
    if (src_rate == static_cast<std::uint32_t>(kTargetRate)) return mono;

    const double ratio = static_cast<double>(src_rate) / kTargetRate;
    const double cutoff_hz = std::min(static_cast<double>(src_rate) * 0.5,
                                      kTargetRate * 0.5) * 0.92;
    const double fc = cutoff_hz / src_rate;  // cycles per source sample
    const int radius = static_cast<int>(
        std::ceil(std::max(4.0, 6.0 * std::max(1.0, ratio))));
    const int width = 2 * radius + 1;
    const double window_denom = radius + 1.0;

    // Precompute a windowed-sinc low-pass kernel indexed by fractional phase.
    std::vector<std::vector<float>> kernel(kPhaseSteps, std::vector<float>(width));
    for (int p = 0; p < kPhaseSteps; ++p) {
        const double frac = static_cast<double>(p) / kPhaseSteps;
        double sum = 0.0;
        for (int j = 0; j < width; ++j) {
            const double x = (j - radius) - frac;
            const double u = 2.0 * fc * x;
            const double sinc = (std::abs(u) < 1e-9) ? 1.0
                                                     : std::sin(kPi * u) / (kPi * u);
            const double hann = 0.5 * (1.0 + std::cos(kPi * x / window_denom));
            kernel[p][static_cast<std::size_t>(j)] = static_cast<float>(sinc * hann);
            sum += kernel[p][static_cast<std::size_t>(j)];
        }
        if (sum != 0.0) {
            for (float& w : kernel[p]) w = static_cast<float>(w / sum);
        }
    }

    const std::size_t out_count = static_cast<std::size_t>(
        std::ceil(static_cast<double>(mono.size()) / ratio));
    std::vector<float> out(out_count, 0.0f);
    const auto last = static_cast<int>(mono.size()) - 1;

    for (std::size_t n = 0; n < out_count; ++n) {
        const double t = n * ratio;
        const int center = static_cast<int>(std::floor(t));
        const int phase = static_cast<int>(
            std::llround((t - center) * kPhaseSteps)) % kPhaseSteps;
        const auto& taps = kernel[static_cast<std::size_t>(phase)];
        double acc = 0.0;
        for (int j = 0; j < width; ++j) {
            const int idx = center + (j - radius);
            if (idx < 0 || idx > last) continue;
            acc += static_cast<double>(mono[static_cast<std::size_t>(idx)]) *
                   taps[static_cast<std::size_t>(j)];
        }
        out[n] = static_cast<float>(acc);
    }
    return out;
}

}  // namespace

std::vector<float> read_wave(const std::filesystem::path& path) {
    const auto bytes = read_bytes(path);
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        throw Error("Not a RIFF/WAVE file: " + path.string());
    }

    std::span<const std::uint8_t> data{bytes};
    std::size_t pos = 12;
    bool have_format = false;
    std::uint16_t format = 0, channels = 0, bits = 0;
    std::uint32_t rate = 0, data_offset = 0, data_size = 0;

    while (pos + 8 <= bytes.size()) {
        const std::size_t size_field = pos + 4;
        const std::size_t body = pos + 8;
        const std::uint32_t declared = le32(data, size_field);
        const std::size_t size = std::min<std::size_t>(declared, bytes.size() - body);
        const bool truncated = size < declared;

        if (std::memcmp(bytes.data() + pos, "fmt ", 4) == 0) {
            if (size < 16) throw Error("Invalid WAVE fmt chunk");
            format = le16(data, body);
            channels = le16(data, body + 2);
            rate = le32(data, body + 4);
            const std::uint16_t block_align = le16(data, body + 12);
            bits = le16(data, body + 14);

            if (format == 0xFFFE) {  // WAVE_FORMAT_EXTENSIBLE
                if (size < 40 || le16(data, body + 16) < 22) {
                    throw Error("Invalid WAVE extensible fmt chunk");
                }
                format = le16(data, body + 24);  // SubFormat GUID Data1 (low word)
            }

            int bytes_per_sample = 0;
            if (format == 1) {
                if (bits != 8 && bits != 16 && bits != 24 && bits != 32) {
                    throw Error("Unsupported WAVE PCM bit depth: " + std::to_string(bits));
                }
                bytes_per_sample = bits / 8;
            } else if (format == 3) {
                if (bits != 32 && bits != 64) {
                    throw Error("Unsupported WAVE float bit depth: " + std::to_string(bits));
                }
                bytes_per_sample = bits / 8;
            } else {
                throw Error("Unsupported WAVE format tag: " + std::to_string(format));
            }

            if (channels == 0 || rate == 0 ||
                block_align != channels * bytes_per_sample) {
                throw Error("Invalid WAVE header");
            }
            have_format = true;
        } else if (std::memcmp(bytes.data() + pos, "data", 4) == 0) {
            if (!have_format) throw Error("WAVE data chunk precedes fmt chunk");
            data_offset = body;
            data_size = size;
            break;
        }

        if (truncated) break;
        pos = body + size + (size & 1);
    }

    if (!have_format || data_size == 0) throw Error("No audio data found in WAVE file");

    const int bytes_per_sample = bits / 8;
    const std::size_t frame_size = static_cast<std::size_t>(channels) * bytes_per_sample;
    const std::size_t frame_count = data_size / frame_size;
    if (frame_count == 0) throw Error("No complete audio frames in WAVE file");

    std::vector<float> mono(frame_count, 0.0f);
    for (std::size_t f = 0; f < frame_count; ++f) {
        const std::size_t base = data_offset + f * frame_size;
        double sum = 0.0;
        for (std::uint16_t c = 0; c < channels; ++c) {
            sum += sample_from_bytes(data, base + static_cast<std::size_t>(c) * bytes_per_sample,
                                     format, bytes_per_sample, bits);
        }
        mono[f] = static_cast<float>(sum / channels);
    }

    return resample_to_16k(mono, rate);
}

void write_wave(const std::filesystem::path& path,
                std::span<const float> pcm,
                std::uint32_t sample_rate,
                WavEncoding encoding) {
    if (sample_rate == 0) {
        throw Error("Invalid WAVE sample rate");
    }
    const bool is_float = (encoding == WavEncoding::Float32);
    const std::uint16_t sample_bytes = is_float ? 4 : 2;
    if (pcm.size() > std::numeric_limits<std::uint32_t>::max() / sample_bytes) {
        throw Error("WAVE audio data too large");
    }

    const std::uint32_t data_size = static_cast<std::uint32_t>(
        pcm.size() * sample_bytes);
    const std::uint32_t byte_rate = sample_rate * sample_bytes;

    std::vector<std::uint8_t> bytes;
    bytes.reserve(44 + data_size);

    auto put16 = [&](std::uint16_t v) {
        bytes.push_back(static_cast<std::uint8_t>(v & 0xff));
        bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
    };
    auto put32 = [&](std::uint32_t v) {
        bytes.push_back(static_cast<std::uint8_t>(v & 0xff));
        bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
        bytes.push_back(static_cast<std::uint8_t>((v >> 16) & 0xff));
        bytes.push_back(static_cast<std::uint8_t>((v >> 24) & 0xff));
    };
    auto put_tag = [&](std::string_view tag) {
        bytes.insert(bytes.end(), tag.begin(), tag.end());
    };

    put_tag("RIFF");
    put32(36 + data_size);
    put_tag("WAVE");
    put_tag("fmt ");
    put32(16);
    put16(is_float ? 3 : 1);                      // IEEE float or PCM
    put16(1);                                     // mono
    put32(sample_rate);
    put32(byte_rate);
    put16(sample_bytes);                          // block align
    put16(is_float ? 32 : 16);                    // bits per sample
    put_tag("data");
    put32(data_size);

    for (const float sample : pcm) {
        if (is_float) {
            // IEEE float WAV can preserve headroom above 0 dBFS without clipping.
            std::uint32_t bits32 = 0;
            std::memcpy(&bits32, &sample, sizeof(bits32));
            put32(bits32);
        } else {
            const float clamped = std::clamp(sample, -1.0f, 1.0f);
            put16(static_cast<std::uint16_t>(
                static_cast<std::int16_t>(std::llround(clamped * 32767.0f))));
        }
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw Error("Couldn't open WAVE file for writing: " + path.string());
    }
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (!out) {
        throw Error("Couldn't write WAVE file: " + path.string());
    }
}

}  // namespace transcript
