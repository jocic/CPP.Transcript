#include <transcript/tinyasr.hpp>
#include <transcript/wave.hpp>

#include <algorithm>
#include <unordered_map>
#include <filesystem>
#include <cctype>
#include <cstddef>
#include <exception>
#include <iostream>
#include <span>
#include <string>

#include "main.h"

const std::unordered_map<std::string,std::string> models = {
    { "sr", "bg-sr-hr-bs-sl-mk.tzf" },
    { "hr", "bg-sr-hr-bs-sl-mk.tzf" },
    { "bs", "bg-sr-hr-bs-sl-mk.tzf" },
    { "sl", "bg-sr-hr-bs-sl-mk.tzf" },
    { "mk", "bg-sr-hr-bs-sl-mk.tzf" },
    { "bg", "bg-sr-hr-bs-sl-mk.tzf" }
};

void print_help(void) {
    
    std::cout << "Usage: transcript OPTION [PARAMETER]... [FLAG]...\n\n"
        "Transcribes the specified WAVE audio file.\n\n";
    
    std::cout << "Available Options:\n\n"
        "    -t | --transcribe : Transcribes the specified file.\n"
        "    -c | --codes      : Prints the codes of supported languages.\n"
        "    -h | --help       : Display this help and exit.\n\n";
    
    std::cout << "Available Parameters:\n\n"
        "    -l | --language : Specifies the desired language.\n"
        "    -f | --file     : Specifies the transcription file.\n";
}

void print_codes(void) {
    
    std::cout << "Available Languages:\n\n"
        "    SR : Serbian\n"
        "    HR : Croatian\n"
        "    BS : Bosnian\n"
        "    SL : Slovenian\n"
        "    MK : Macedonian\n"
        "    BG : Bulgarian\n";
}

// std::cout << "tinyasr version: " << transcript::Models::version() << '\n';

int transcribe(std::string &file, std::string &language) {
    
    if (!std::filesystem::exists(file)) {
        std::cerr << "[x] Missing file..." << std::endl;
        return 1;
    }
    
    //////////////////////////////////
    
    for (auto &ch : language) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    
    auto model = models.find(language);
    
    if (language.empty() || model == models.end()) {
        std::cerr << "[x] Unsupported language..." << std::endl;
        return 2;
    }
    
    std::string model_file = "data/models/" + model->second;
    
    if (!std::filesystem::exists(model_file)) {
        std::cerr << "[x] Missing language model..." << std::endl;
        return 3;
    }
    
    //////////////////////////////////
    
    std::string sillero_model = "data/silero_vad.onnx";
    
    if (!std::filesystem::exists(sillero_model)) {
        std::cerr << "[x] Missing sillero model..." << std::endl;
        return 4;
    }
    
    //////////////////////////////////
    
    try {
        const auto pcm = transcript::read_wave(file);

        auto models = transcript::Models::from_files(model_file, sillero_model);
        transcript::File file(models, language, 1);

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

int main(int argc, char* argv[]) {
    
    OPTION option = OPTION_NONE;
    
    std::string language, file;
    
    for (int i = 1; i < argc; i++) {
        
        std::string arg = std::string(argv[i]);
        
        // Options
        
        if (arg == "-c" || arg == "--codes") {
            option = OPTION_CODES;
        } else if (arg == "-t" || arg == "--transcribe") {
            option = OPTION_TRANSCRIBE;
        } else if (arg == "-h" || arg == "--help") {
            option = OPTION_HELP;
        }
        
        // Parameters
        
        else if ((i + 1) < argc) {
            if (arg == "-l" || arg == "--language") {
                language = argv[i + 1];
            } else if (arg == "-f" || arg == "--file") {
                file = argv[i + 1];
            }
        }
    }
    
    switch (option) {
        
        case OPTION_NONE:
        case OPTION_HELP: {
            print_help();
        } break;
        
        case OPTION_CODES: {
            print_codes();
        } break;
        
        case OPTION_TRANSCRIBE: {
            return transcribe(file, language);
        }
    }
    
    return 0;
}
