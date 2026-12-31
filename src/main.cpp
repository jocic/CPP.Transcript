#include <transcript/tinyasr.hpp>
#include <transcript/wave.hpp>

#include <algorithm>
#include <unordered_map>
#include <filesystem>
#include <exception>
#include <iostream>
#include <string>

#include "main.h"
#include "util.h"

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

const std::unordered_map<std::string,std::string> models = {
    { "sr", "bg-sr-hr-bs-sl-mk.tzf" },
    { "hr", "bg-sr-hr-bs-sl-mk.tzf" },
    { "bs", "bg-sr-hr-bs-sl-mk.tzf" },
    { "sl", "bg-sr-hr-bs-sl-mk.tzf" },
    { "mk", "bg-sr-hr-bs-sl-mk.tzf" },
    { "bg", "bg-sr-hr-bs-sl-mk.tzf" },
    { "en", "en-es-it-pt.tzf" },
    { "es", "en-es-it-pt.tzf" },
    { "it", "en-es-it-pt.tzf" },
    { "pt", "en-es-it-pt.tzf" },
    { "fr", "fr-de.tzf" },
    { "de", "fr-de.tzf" },
    { "zh", "zh3_ship.tzf" }
};

std::string runtime_dir;

std::string language = "none";
std::string file     = "";
std::string format   = "json";

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

ERROR print_help(void) {
    
    std::cout << "Usage: transcript OPTION [PARAMETER]... [FLAG]...\n\n"
        "Transcribes the specified WAVE audio file or MIC stream.\n\n";
    
    std::cout << "Options:\n\n"
        "    -h | --help       : Display this help and exit.\n"
        "    -v | --version    : Display version number.\n\n";
    
    std::cout << "Parameters:\n\n"
        "    -l | --language : Specify the desired language.\n"
        "    -f | --file     : Specify the transcription file.\n"
        "    -F | --format   : Specify the output format.\n\n";
    
    std::cout << "Languages Codes:\n\n"
        "    EN : English\n"
        "    ZH : Chinese\n"
        "    ES : Spanish\n"
        "    FR : French\n"
        "    DE : German\n"
        "    SR : Serbian\n"
        "    HR : Croatian\n"
        "    BS : Bosnian\n"
        "    SL : Slovenian\n"
        "    MK : Macedonian\n"
        "    BG : Bulgarian\n"
        "    IT : Italian\n"
        "    PT : Portuguese\n\n";
    
    std::cout << "Output Formats:\n\n"
        "    JSON      : Set the output format to a timestamped JSON object.\n"
        "    PLAINTEXT : Set the output format to plaintext.\n";
    
    return ERROR_NONE;
}

ERROR print_version(void) {
    
    std::cout << "==============\n"
        "= Transcript =\n"
        "==============\n\n";
    
    std::cout << "Program Version:"
        " " << VERSION << "\n";
    
    std::cout << "TinyASR Version:" <<
        " " << transcript::Models::version() << "\n\n";
    
    std::cout << "Copyright (C) 2027\n"
        "  Đorđe Jocić\n\n";
    
    std::cout << "Apache License v2.0\n"
        "  https://www.apache.org/licenses/LICENSE-2.0>\n";
    
    return ERROR_NONE;
}

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

ERROR transcribe(void) {
    
    runtime_dir = std::filesystem::
        canonical("/proc/self/exe").parent_path();
    
    to_lowercase(language);
    to_lowercase(format);
    
    if (file.empty()) {
        return __transcribe_LIVE();
    }
    
    return __transcribe_FILE();
}

ERROR __transcribe_FILE(void) {
    
    auto model = models.find(language);
    
    //////////////////////////////////////////////////////////////
    
    if (!std::filesystem::exists(file)) {
        std::cerr << "Missing file: " << file << std::endl;
        return ERROR_FILE;
    }
    
    if (model == models.end()) {
        std::cerr << "Unsupported language: " << language << std::endl;
        return ERROR_LANGUAGE;
    }
    
    //////////////////////////////////////////////////////////////
        
    std::string sillero_path  = runtime_dir +
        "/data/models/silero_vad.onnx";
    
    std::string model_path = runtime_dir +
        "/data/models/" + model->second;
    
    if (!std::filesystem::exists(sillero_path)) {
        std::cerr << "Missing sillero model..." << std::endl;
        return ERROR_SILLERO;
    }
    
    if (!std::filesystem::exists(model_path)) {
        std::cerr << "Missing language model..." << std::endl;
        return ERROR_MODEL;
    }
    
    //////////////////////////////////////////////////////////////
    
    try {
        
        const std::size_t chunk = 16000;
    
        const auto pcm = transcript::read_wave(file);
        
        const auto tinyasr = transcript::Models::
            from_files(model_path, sillero_path);
        
        std::string json_output = "";
        
        transcript::File file(tinyasr, language, 1);
        
        auto drain = [&]() {
            while (const auto json = file.next()) {
                json_output += *json;
            }
        };
        
        for (std::size_t i = 0; i < pcm.size(); i += chunk) {
            
            file.push(std::span<const float>
                { pcm.data() + i, std::min(chunk, pcm.size() - i) });
            
            drain();
        }
        
        file.finish();
        
        drain();
        
        if (format == "json") {
            std::cout << json_output << std::endl;
        } else if (format == "plaintext") {
            if (language == "zh") {
                std::cout << to_plaintext(json_output, false) << std::endl;
            } else {
                std::cout << to_plaintext(json_output, true) << std::endl;
            }
        }
    
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return ERROR_RUNTIME;
    }
    
    return ERROR_NONE;
}

ERROR __transcribe_LIVE(void) {
    
    std::cout << ":D" << std::endl;
    
    return ERROR_NONE;
}

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

int main(int argc, char* argv[]) {
    
    OPTION option = OPTION_NONE;
    
    for (int i = 1; i < argc; i++) {
        
        std::string argument = std::string(argv[i]);
        
        // Options
        
        if (argument == "-h" || argument == "--help") {
            option = OPTION_HELP;
        } else if (argument == "-v" || argument == "--version") {
            option = OPTION_VERSION;
        }
        
        // Parameters
        
        else if ((i + 1) < argc) {
            if (argument == "-l" || argument == "--language") {
                option = OPTION_TRANSCRIBE;
                language = argv[i + 1];
            } else if (argument == "-f" || argument == "--file") {
                option = OPTION_TRANSCRIBE;
                file = argv[i + 1];
            } else if (argument == "-F" || argument == "--format") {
                format = argv[i + 1];
            }
        }
    }
    
    //////////////////////////////////////////////////////////////
    
    ERROR ret = ERROR_NONE;
    
    switch (option) {
        
        case OPTION_NONE:
        case OPTION_HELP: {
            ret = print_help();
        } break;
        
        case OPTION_VERSION: {
            ret = print_version();
        } break;
        
        default: {
            ret = transcribe();
        }
    }
    
    return ret;
}
