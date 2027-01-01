#include <transcript/tinyasr.hpp>
#include <transcript/wave.hpp>

#include <chrono>
#include <csignal>
#include <cstdint>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "main.h"
#include "util.h"
#include "microphone.h"
#include "clipboard.h"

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
    { "zh", "zh3_ship.tzf" },
    { "ja", "ja.tzf" }
};

std::string runtime_dir;

std::string language = "none";
std::string file     = "";
std::string format   = "plaintext";

bool archive = false;
bool copy    = false;
bool verbose = false;

namespace {

bool write_text_file(const std::filesystem::path& path,
                     const std::string& text) {
    
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        std::cerr << "Couldn't write transcription file: "
                  << path << std::endl;
        return false;
    }
    
    out << text << '\n';
    
    return static_cast<bool>(out);
}

std::string archive_stamp() {
    
    const auto now = std::chrono::system_clock::now();
    const auto time = std::chrono::system_clock::to_time_t(now);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    
    std::ostringstream oss;
    oss << std::put_time(std::localtime(&time), "%Y%m%d_%H%M%S")
        << '_' << std::setfill('0') << std::setw(3) << ms.count();
    
    return oss.str();
}

}  // namespace

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

ERROR print_help(void) {
    
    std::cout << "Usage: transcript OPTION [PARAMETER]... [FLAG]...\n\n"
        "Transcribes the specified WAVE audio file or MIC stream.\n\n";
    
    std::cout << "Options:\n\n"
        "    -t | --transcribe : Transcribe audio, video or live recording.\n"
        "    -h | --help       : Display this help and exit.\n"
        "    -V | --version    : Display version number.\n\n";
    
    std::cout << "Parameters:\n\n"
        "    -l | --language : Specify the desired language.\n"
        "    -f | --file     : Specify the transcription file.\n"
        "    -F | --format   : Specify the output format.\n\n";

    std::cout << "Flags:\n\n"
        "    -a | --archive : Archive the transcription.\n"
        "    -c | --copy    : Copy transcription to clipboard.\n"
        "    -v | --verbose : Increase verbosity.\n\n";
    
    std::cout << "Languages Codes:\n\n"
        "    BG : Bulgarian\n"
        "    BS : Bosnian\n"
        "    DE : German\n"
        "    EN : English\n"
        "    ES : Spanish\n"
        "    FR : French\n"
        "    HR : Croatian\n"
        "    IT : Italian\n"
        "    JA : Japanese\n"
        "    MK : Macedonian\n"
        "    PT : Portuguese\n"
        "    SL : Slovenian\n"
        "    SR : Serbian\n"
        "    ZH : Chinese\n\n";
    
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
    
    const auto pcm = transcript::read_wave(file);
    
    std::string output = transcribe_pcm(pcm, model_path,
        sillero_path, language, format);
    
    std::cout << output << std::endl;
    
    if (archive) {
        std::filesystem::path txt_path(file);
        txt_path.replace_extension(".txt");
        if (!write_text_file(txt_path, output)) {
            return ERROR_RUNTIME;
        }
    }
    
    if (copy) {
        copy_to_clipboard(output);
    }
    
    return ERROR_NONE;
}

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

ERROR __transcribe_LIVE(void) {
    
    ERROR ret;
    
    std::vector<float> pcm;
    
    auto model = models.find(language);
    
    //////////////////////////////////////////////////////////////
    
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
    
    struct sigaction stop_action {};
    struct sigaction old_int     {};
    struct sigaction old_term    {};
    
    auto stop_recording = [](int signum) {
        mic_stop();
    };
    
    auto restore_signals = [&]() {
        sigaction(SIGINT, &old_int, nullptr);
        sigaction(SIGTERM, &old_term, nullptr);
    };
    
    auto collect = [&](std::span<const float> samples) {
        pcm.insert(pcm.end(), samples.begin(), samples.end());
    };
    
    sigemptyset(&stop_action.sa_mask);
    
    stop_action.sa_flags   = 0;
    stop_action.sa_handler = stop_recording;
    
    sigaction(SIGINT, &stop_action, &old_int);
    sigaction(SIGTERM, &stop_action, &old_term);
    
    //////////////////////////////////////////////////////////////
    
    if ((ret = mic_open()) != ERROR_NONE) {
        restore_signals();
        return ret;
    }
    
    if (verbose) {
        std::cout << "Starting to record..." << std::endl;
    }
    
    std::cout << "Press Ctrl+C to stop..." << std::endl;
    
    while (mic_streaming()) {
        
        if ((ret = mic_callback(collect)) != ERROR_NONE) {
            
            mic_close();
            restore_signals();
            
            return ret;
        }
    }
    
    //////////////////////////////////////////////////////////////
    
    mic_callback(collect); // Drain audio captured just before stopping...
    
    if (verbose) {
        std::cout << "Stopping to record..." << std::endl;
    }
    
    if ((ret = mic_close()) != ERROR_NONE) {
        restore_signals();
        return ret;
    }
    
    if (pcm.empty()) {
        restore_signals();
        std::cerr << "No audio captured..." << std::endl;
        return ERROR_RUNTIME;
    }
    
    std::string output = transcribe_pcm(pcm, model_path,
        sillero_path, language, format);
    
    std::cout << output << std::endl;
    
    if (archive) {
        const std::string stem = "transcript_" + archive_stamp();
        const std::filesystem::path txt_path = stem + ".txt";
        const std::filesystem::path wav_path = stem + ".wav";
        
        if (!write_text_file(txt_path, output)) {
            restore_signals();
            return ERROR_RUNTIME;
        }
        
        try {
            transcript::write_wave(wav_path, mic_samples(),
                static_cast<std::uint32_t>(mic_sample_rate()),
                transcript::WavEncoding::Float32);
        } catch (const std::exception& e) {
            std::cerr << e.what() << std::endl;
            restore_signals();
            return ERROR_RUNTIME;
        }
    }
    
    if (copy) {
        copy_to_clipboard(output);
    }
    
    restore_signals();
    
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
        
        if (argument == "-t" || argument == "--transcribe") {
            option = OPTION_TRANSCRIBE;
        } else if (argument == "-h" || argument == "--help") {
            option = OPTION_HELP;
        } else if (argument == "-V" || argument == "--version") {
            option = OPTION_VERSION;
        }
        
        // Flags
        
        else if (argument == "-a" || argument == "--archive") {
            archive = true;
        } else if (argument == "-c" || argument == "--copy") {
            copy = true;
        } else if (argument == "-v" || argument == "--verbose") {
            verbose = true;
        }
        
        // Parameters
        
        else if ((i + 1) < argc) {
            if (argument == "-l" || argument == "--language") {
                language = argv[++i];
            } else if (argument == "-f" || argument == "--file") {
                file = argv[++i];
            } else if (argument == "-F" || argument == "--format") {
                format = argv[++i];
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
