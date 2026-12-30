#include <transcript/tinyasr.hpp>

#include <algorithm>
#include <cstddef>
#include <exception>
#include <iostream>
#include <span>
#include <string>

int main(int argc, char* argv[]) {
    if (argc < 4) {
        std::cerr << "Usage: " << argv[0]
                  << " <model.tzf> <silero_vad.onnx> <audio_16k_mono.f32> [lang]\n";
        return 1;
    }

    try {
        const auto pcm = transcript::read_pcm(argv[3]);
        const std::string lang = (argc >= 5) ? argv[4] : "sr";

        std::cout << "tinyasr version: " << transcript::Models::version() << '\n';

        auto models = transcript::Models::from_files(argv[1], argv[2]);
        transcript::File file(models, lang, 1);

        const auto drain = [&file]() {
            while (const auto json = file.next()) std::cout << *json << '\n';
        };

        constexpr std::size_t chunk = 16000;  // 1s chunks
        for (std::size_t i = 0; i < pcm.size(); i += chunk) {
            file.push(std::span<const float>{pcm.data() + i,
                                             std::min(chunk, pcm.size() - i)});
            drain();
        }
        file.finish();
        drain();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
