#include <transcript/tinyasr.hpp>
#include <transcript/wave.hpp>

#include <portaudio.h>

#include <algorithm>
#include <csignal>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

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
    { "zh", "zh3_ship.tzf" },
    { "ja", "ja.tzf" }
};

std::string runtime_dir;

std::string language = "none";
std::string file     = "";
std::string format   = "plaintext";

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

ERROR print_help(void) {
    
    std::cout << "Usage: transcript OPTION [PARAMETER]... [FLAG]...\n\n"
        "Transcribes the specified WAVE audio file or MIC stream.\n\n";
    
    std::cout << "Options:\n\n"
        "    -t | --transcribe : Transcribes audio, video or live recording.\n"
        "    -h | --help       : Display this help and exit.\n"
        "    -v | --version    : Display version number.\n\n";
    
    std::cout << "Parameters:\n\n"
        "    -l | --language : Specify the desired language.\n"
        "    -f | --file     : Specify the transcription file.\n"
        "    -F | --format   : Specify the output format.\n\n";
    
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
            if (language == "zh" || language == "ja") {
                std::cout << to_plaintext(json_output, false) << std::endl;
            } else {
                std::cout << to_plaintext(json_output, true) << std::endl;
            }
        }
    
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return ERROR_RUNTIME;
    }
    
    return ERROR_NONE;
}

namespace {

volatile sig_atomic_t g_stop_live = 0;

void on_live_stop(int) {
    g_stop_live = 1;
}

class PortAudio {
public:
    PortAudio() {
        const PaError err = Pa_Initialize();
        if (err != paNoError) {
            throw std::runtime_error(std::string("PortAudio init failed: ") +
                                     Pa_GetErrorText(err));
        }
        initialized_ = true;
    }
    ~PortAudio() {
        if (initialized_) Pa_Terminate();
    }

    PortAudio(const PortAudio&) = delete;
    PortAudio& operator=(const PortAudio&) = delete;

private:
    bool initialized_ = false;
};

int record_callback(const void* input, void* /*output*/,
                    unsigned long frame_count,
                    const PaStreamCallbackTimeInfo* /*time_info*/,
                    PaStreamCallbackFlags /*status_flags*/, void* user_data) {
    auto* pcm = static_cast<std::vector<float>*>(user_data);
    if (input != nullptr && frame_count > 0) {
        const auto* samples = static_cast<const float*>(input);
        pcm->insert(pcm->end(), samples, samples + frame_count);
    }
    return g_stop_live != 0 ? paComplete : paContinue;
}

}  // namespace

ERROR __transcribe_LIVE(void) {

    auto model = models.find(language);

    if (model == models.end()) {
        std::cerr << "Unsupported language: " << language << std::endl;
        return ERROR_LANGUAGE;
    }

    //////////////////////////////////////////////////////////////

    std::string sillero_path = runtime_dir + "/data/models/silero_vad.onnx";
    std::string model_path = runtime_dir + "/data/models/" + model->second;

    if (!std::filesystem::exists(sillero_path)) {
        std::cerr << "Missing sillero model..." << std::endl;
        return ERROR_SILLERO;
    }

    if (!std::filesystem::exists(model_path)) {
        std::cerr << "Missing language model..." << std::endl;
        return ERROR_MODEL;
    }

    //////////////////////////////////////////////////////////////

    PaStream* stream = nullptr;
    g_stop_live = 0;

    struct sigaction stop_action {};
    stop_action.sa_handler = on_live_stop;
    sigemptyset(&stop_action.sa_mask);
    stop_action.sa_flags = 0;

    struct sigaction old_int {};
    struct sigaction old_term {};

    sigaction(SIGINT, &stop_action, &old_int);
    sigaction(SIGTERM, &stop_action, &old_term);

    try {
        std::vector<float> pcm;
        pcm.reserve(16000 * 30);  // 30 seconds upfront

        {
            PortAudio portaudio;

            PaStreamParameters input {};
            input.device = Pa_GetDefaultInputDevice();
            if (input.device == paNoDevice) {
                throw std::runtime_error("No default input device (microphone) found");
            }

            const PaDeviceInfo* info = Pa_GetDeviceInfo(input.device);
            input.channelCount = 1;
            input.sampleFormat = paFloat32;
            input.suggestedLatency = info ? info->defaultLowInputLatency : 0.0;
            input.hostApiSpecificStreamInfo = nullptr;

            PaError err = Pa_OpenStream(&stream, &input, nullptr, 16000.0, 1600,
                                        paClipOff, record_callback, &pcm);
            if (err != paNoError) {
                throw std::runtime_error(std::string("Failed to open input stream: ") +
                                         Pa_GetErrorText(err));
            }

            err = Pa_StartStream(stream);
            if (err != paNoError) {
                Pa_CloseStream(stream);
                stream = nullptr;
                throw std::runtime_error(std::string("Failed to start input stream: ") +
                                         Pa_GetErrorText(err));
            }

            std::cerr << "Listening... press Ctrl+C to stop." << std::endl;
            while (Pa_IsStreamActive(stream) == 1) {
                Pa_Sleep(100);
            }

            err = Pa_CloseStream(stream);
            stream = nullptr;
            if (err != paNoError) {
                throw std::runtime_error(std::string("Failed to close input stream: ") +
                                         Pa_GetErrorText(err));
            }
        }

        if (pcm.empty()) {
            sigaction(SIGINT, &old_int, nullptr);
            sigaction(SIGTERM, &old_term, nullptr);
            std::cerr << "No audio captured from microphone" << std::endl;
            return ERROR_RUNTIME;
        }

        const std::size_t chunk = 16000;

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
            file.push(std::span<const float>{pcm.data() + i,
                                             std::min(chunk, pcm.size() - i)});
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
        if (stream != nullptr) {
            Pa_CloseStream(stream);
            stream = nullptr;
        }
        sigaction(SIGINT, &old_int, nullptr);
        sigaction(SIGTERM, &old_term, nullptr);
        std::cerr << e.what() << '\n';
        return ERROR_RUNTIME;
    }

    sigaction(SIGINT, &old_int, nullptr);
    sigaction(SIGTERM, &old_term, nullptr);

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
        } else if (argument == "-v" || argument == "--version") {
            option = OPTION_VERSION;
        }
        
        // Parameters
        
        else if ((i + 1) < argc) {
            if (argument == "-l" || argument == "--language") {
                language = argv[i + 1];
            } else if (argument == "-f" || argument == "--file") {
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
