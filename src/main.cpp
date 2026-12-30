#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <tinyasr.h>

namespace {

using Models = std::unique_ptr<tinyasr_models, decltype(&tinyasr_free)>;

using File = std::unique_ptr<tinyasr_file, decltype(&tinyasr_file_free)>;

std::optional<std::vector<std::uint8_t>> read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;

    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>{in},
                                    std::istreambuf_iterator<char>{}};
    if (bytes.empty() || in.bad()) return std::nullopt;
    return bytes;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 4) {
        std::cerr << "Usage: " << argv[0]
                  << " <model.tzf> <silero_vad.onnx> <audio_16k_mono.f32> [lang]\n";
        return 1;
    }

    auto asr = read_file(argv[1]);
    auto vad = read_file(argv[2]);
    auto pcm_bytes = read_file(argv[3]);
    const std::string lang = (argc >= 5) ? argv[4] : "sr";

    if (!asr || !vad || !pcm_bytes) {
        std::cerr << "Failed to read input files.\n";
        return 1;
    }

    std::cout << "tinyasr version: " << tinyasr_version() << '\n';

    std::array<char, 1024> err{};
    const auto error_message = [&err]() -> const char* {
        return err[0] != '\0' ? err.data() : "unknown error";
    };

    // `file` is declared after `models` so it is destroyed (freed) first.
    Models models{tinyasr_load(asr->data(), asr->size(), vad->data(), vad->size(),
                               err.data(), err.size()),
                  &tinyasr_free};
    if (!models) {
        std::cerr << "tinyasr_load failed: " << error_message() << '\n';
        return 1;
    }

    err.fill('\0');
    File file{tinyasr_file_new(models.get(), lang.c_str(), 1, err.data(), err.size()),
              &tinyasr_file_free};
    if (!file) {
        std::cerr << "tinyasr_file_new failed: " << error_message() << '\n';
        return 1;
    }

    const std::size_t num_samples = pcm_bytes->size() / sizeof(float);
    std::vector<float> samples(num_samples);
    if (num_samples != 0) {
        std::memcpy(samples.data(), pcm_bytes->data(), num_samples * sizeof(float));
    }
    pcm_bytes.reset();

    const auto drain = [&file]() {
        while (const char* json = tinyasr_file_next(file.get())) {
            std::cout << json << '\n';
        }
    };

    constexpr std::size_t chunk = 16000;  // 1s chunks
    for (std::size_t i = 0; i < num_samples; i += chunk) {
        const std::size_t n = std::min(chunk, num_samples - i);
        tinyasr_file_push(file.get(), samples.data() + i, n);
        drain();
    }

    tinyasr_file_finish(file.get());
    drain();
    return 0;
}
