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
#include <string_view>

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
    { "bg", "bg-sr-hr-bs-sl-mk.tzf" }
};

std::string runtime_dir;
std::string language;
std::string file;
std::string format;

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

namespace {

void append_utf8(std::string& out, unsigned cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

unsigned hex4(std::string_view s, std::size_t pos, bool& ok) {
    unsigned value = 0;
    for (std::size_t k = 0; k < 4; ++k) {
        const char h = s[pos + k];
        unsigned d = 0;
        if (h >= '0' && h <= '9') d = static_cast<unsigned>(h - '0');
        else if (h >= 'a' && h <= 'f') d = static_cast<unsigned>(10 + h - 'a');
        else if (h >= 'A' && h <= 'F') d = static_cast<unsigned>(10 + h - 'A');
        else { ok = false; return 0; }
        value = (value << 4) | d;
    }
    return value;
}

std::string decode_json_string(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c != '\\' || i + 1 >= s.size()) {
            out.push_back(c);
            continue;
        }
        switch (s[++i]) {
            case '"':  out.push_back('"');  break;
            case '\\': out.push_back('\\'); break;
            case '/':  out.push_back('/');  break;
            case 'b':  out.push_back('\b'); break;
            case 'f':  out.push_back('\f'); break;
            case 'n':  out.push_back('\n'); break;
            case 'r':  out.push_back('\r'); break;
            case 't':  out.push_back('\t'); break;
            case 'u': {
                if (i + 4 >= s.size()) break;
                bool ok = true;
                unsigned cp = hex4(s, i + 1, ok);
                i += 4;
                if (!ok) break;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 < s.size() &&
                    s[i + 1] == '\\' && s[i + 2] == 'u') {
                    bool ok2 = true;
                    const unsigned low = hex4(s, i + 3, ok2);
                    if (ok2 && low >= 0xDC00 && low <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        i += 6;
                    }
                }
                append_utf8(out, cp);
                break;
            }
            default: break;
        }
    }
    return out;
}

// Appends the "text" values of every segment in a tinyasr JSON array, joined by spaces.
void append_transcribed_text(const std::string& json, bool& first, std::ostream& out) {
    std::size_t pos = 0;
    while ((pos = json.find("\"text\"", pos)) != std::string::npos) {
        pos += 6;
        const std::size_t colon = json.find(':', pos);
        if (colon == std::string::npos) break;
        const std::size_t begin = json.find('"', colon + 1);
        if (begin == std::string::npos) break;
        std::size_t end = begin + 1;
        while (end < json.size()) {
            if (json[end] == '\\') { end += 2; continue; }
            if (json[end] == '"') break;
            ++end;
        }
        if (end >= json.size()) break;
        if (!first) out << ' ';
        first = false;
        out << decode_json_string(std::string_view{json}.substr(begin + 1, end - begin - 1));
        pos = end + 1;
    }
}

}  // namespace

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
        "    SR : Serbian\n"
        "    HR : Croatian\n"
        "    BS : Bosnian\n"
        "    SL : Slovenian\n"
        "    MK : Macedonian\n"
        "    BG : Bulgarian\n\n";
    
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
    
        const auto pcm = transcript::read_wave(file);
        
        auto tinyasr = transcript::Models::
            from_files(model_path, sillero_path);
        
        transcript::File file(tinyasr, language, 1);
        
        bool first = true;
        
        const auto drain = [&]() {
            while (const auto json = file.next()) {
                if (format == "json") {
                    std::cout << *json << '\n';
                } else if (format == "plaintext") {
                    append_transcribed_text(*json, first, std::cout);
                }
            }
        };
        
        constexpr std::size_t chunk = 16000;
        
        for (std::size_t i = 0; i < pcm.size(); i += chunk) {
            
            file.push(std::span<const float>
                { pcm.data() + i, std::min(chunk, pcm.size() - i) });
            
            drain();
        }
        
        file.finish();
        
        drain();
        
        if (format == "plaintext" && !first) {
            std::cout << '\n';
        }
    
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return ERROR_RUNTIME;
    }
    
    return ERROR_NONE;
}

ERROR __transcribe_LIVE(void) {
    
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
