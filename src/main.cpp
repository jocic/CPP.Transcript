#include <transcript/tinyasr.hpp>
#include <transcript/wave.hpp>

#include <portaudio.h>

#include <algorithm>
#include <csignal>
#include <cstdint>
#include <cmath>
#include <exception>
#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "main.h"
#include "util.h"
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

bool copy = false;

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

ERROR print_help(void) {
    
    std::cout << "Usage: transcript OPTION [PARAMETER]... [FLAG]...\n\n"
        "Transcribes the specified WAVE audio file or MIC stream.\n\n";
    
    std::cout << "Options:\n\n"
        "    -t | --transcribe : Transcribe audio, video or live recording.\n"
        "    -h | --help       : Display this help and exit.\n"
        "    -v | --version    : Display version number.\n\n";
    
    std::cout << "Parameters:\n\n"
        "    -l | --language : Specify the desired language.\n"
        "    -f | --file     : Specify the transcription file.\n"
        "    -F | --format   : Specify the output format.\n\n";

    std::cout << "Flags:\n\n"
        "    -c | --copy : Copy transcription to clipboard.\n\n";
    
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
        
        std::string output;
        
        if (format == "json") {
            output = json_output;
        } else if (format == "plaintext") {
            if (language == "zh" || language == "ja") {
                output = to_plaintext(json_output, false);
            } else {
                output = to_plaintext(json_output, true);
            }
        }

        std::cout << output << std::endl;

        if (copy) {
            copy_to_clipboard(output);
            //paste_clipboard();
        }
    
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return ERROR_RUNTIME;
    }
    
    return ERROR_NONE;
}

////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////

ERROR __transcribe_LIVE(void) {
    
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
    
    static volatile sig_atomic_t stop_requested = 0;
    stop_requested = 0;
    
    auto on_stop = [](int) {
        stop_requested = 1;
    };
    
    struct sigaction stop_action {};
    stop_action.sa_handler = on_stop;
    sigemptyset(&stop_action.sa_mask);
    stop_action.sa_flags = 0;
    
    struct sigaction old_int {};
    struct sigaction old_term {};
    
    sigaction(SIGINT, &stop_action, &old_int);
    sigaction(SIGTERM, &stop_action, &old_term);
    
    auto restore_signals = [&]() {
        sigaction(SIGINT, &old_int, nullptr);
        sigaction(SIGTERM, &old_term, nullptr);
    };
    
    PaError            err;
    PaDeviceIndex      device_index;
    PaDeviceInfo*      device_info;
    PaStream*          device_stream;
    PaStreamParameters stream_params;
    double             source_rate;
    
    AUDIO_DATA samples;
    
    try {
    
    err = Pa_Initialize();
    if (err != paNoError) {
        throw std::runtime_error("Initialization failed...");
    }
    
    device_index = Pa_GetDefaultInputDevice();
    if (device_index == paNoDevice) {
        throw std::runtime_error("Input device not found...");
    }
    
    device_info = (PaDeviceInfo*)Pa_GetDeviceInfo(device_index);
    if (device_info == NULL) {
        throw std::runtime_error("Device info unavailable...");
    }
    
    source_rate = device_info->defaultSampleRate;
    
    auto recoring_fn = [](
        const void *input, void *output,
        unsigned long frame_count,
        const PaStreamCallbackTimeInfo* time_info,
        PaStreamCallbackFlags status_flags,
        void *user_data) -> PaError {
        
        AUDIO_DATA* data = (AUDIO_DATA*)user_data;
        
        if (input != NULL && frame_count > 0) {
            const int16_t* iptr = (const int16_t*)input;
            data->buffer.insert(data->buffer.end(),
                iptr, iptr + frame_count);
            data->pointer = data->buffer.size();
        }
        
        return stop_requested != 0 ? paComplete : paContinue;
    };
    
    std::cout << "Device Name: " << device_info->name << std::endl
         << "Sample Rate " << source_rate << std::endl
         << "Max Input Channels: " << device_info->maxInputChannels << std::endl;

    samples.length  = 0;
    samples.pointer = 0;
    
    stream_params.device                    = device_index;
    stream_params.channelCount              = 1;
    stream_params.sampleFormat              = paInt16;
    stream_params.suggestedLatency          = device_info->defaultLowInputLatency;
    stream_params.hostApiSpecificStreamInfo = NULL;

    err = Pa_OpenStream(&device_stream, &stream_params, NULL,
        source_rate, 1600,
        paNoFlag, recoring_fn, &samples);
    
    if (err != paNoError) {
        throw std::runtime_error("Couln't open stream...");
    }
    
    std::cout << "[*] Starting to record..." << std::endl
              << "[*] Press Ctrl+C to stop..." << std::endl;
    
    err = Pa_StartStream(device_stream);
    if (err != paNoError) {
        throw std::runtime_error("Coulnd't start stream...");
    }
    
    while (Pa_IsStreamActive(device_stream) == 1 && stop_requested == 0) {
        Pa_Sleep(100);
    }
    
    std::cout << "[*] Stopping to record..." << std::endl;
    
    err = Pa_CloseStream(device_stream);
    if (err != paNoError) {
        throw std::runtime_error("Couldn't close stream...");
    }
    
    err = Pa_Terminate();
    if (err != paNoError) {
        throw std::runtime_error("Termination failed...");
    }
    
    } catch (...) {
        restore_signals();
        throw;
    }
    
    uint8_t  buffer[4];
    uint8_t  channel_count;
    uint32_t sample_rate;
    uint16_t bits_per_sample;
    uint32_t byte_rate;
    uint32_t subchunk2_size;
    uint32_t chunk_size;
    
    try {
        
        constexpr double target_rate = 16000.0;
        
        std::vector<float> mono;
        mono.reserve(samples.buffer.size());
        for (const int16_t sample : samples.buffer) {
            mono.push_back(static_cast<float>(sample) / 32768.0f);
        }
        
        std::vector<float> pcm;
        
        if (source_rate == target_rate) {
            pcm = std::move(mono);
        } else if (source_rate > 0.0 && !mono.empty()) {
            constexpr double pi = 3.14159265358979323846;
            constexpr int phase_steps = 256;
            
            const double ratio = source_rate / target_rate;
            const double cutoff_hz =
                std::min(source_rate * 0.5, target_rate * 0.5) * 0.92;
            const double fc = cutoff_hz / source_rate;
            const int radius = static_cast<int>(
                std::ceil(std::max(4.0, 6.0 * std::max(1.0, ratio))));
            const int width = 2 * radius + 1;
            const double window_denom = radius + 1.0;
            
            std::vector<std::vector<float>> kernel(phase_steps,
                std::vector<float>(static_cast<std::size_t>(width)));
            
            for (int p = 0; p < phase_steps; ++p) {
                const double frac = static_cast<double>(p) / phase_steps;
                double sum = 0.0;
                
                for (int j = 0; j < width; ++j) {
                    const double x = (j - radius) - frac;
                    const double u = 2.0 * fc * x;
                    const double sinc = (std::abs(u) < 1e-9)
                        ? 1.0 : std::sin(pi * u) / (pi * u);
                    const double hann = 0.5 *
                        (1.0 + std::cos(pi * x / window_denom));
                    const float weight = static_cast<float>(sinc * hann);
                    kernel[static_cast<std::size_t>(p)]
                          [static_cast<std::size_t>(j)] = weight;
                    sum += weight;
                }
                
                if (sum != 0.0) {
                    for (float& weight : kernel[static_cast<std::size_t>(p)]) {
                        weight = static_cast<float>(weight / sum);
                    }
                }
            }
            
            const std::size_t out_count = static_cast<std::size_t>(
                std::ceil(static_cast<double>(mono.size()) / ratio));
            const auto last = static_cast<int>(mono.size()) - 1;
            
            pcm.reserve(out_count);
            
            for (std::size_t n = 0; n < out_count; ++n) {
                const double t = static_cast<double>(n) * ratio;
                const int center = static_cast<int>(std::floor(t));
                const int phase = static_cast<int>(
                    std::llround((t - static_cast<double>(center)) * phase_steps))
                    % phase_steps;
                const auto& taps = kernel[static_cast<std::size_t>(phase)];
                double acc = 0.0;
                
                for (int j = 0; j < width; ++j) {
                    const int idx = center + (j - radius);
                    if (idx < 0 || idx > last) continue;
                    acc += static_cast<double>(mono[static_cast<std::size_t>(idx)]) *
                           taps[static_cast<std::size_t>(j)];
                }
                
                pcm.push_back(static_cast<float>(acc));
            }
        }
        
        if (pcm.empty()) {
            restore_signals();
            std::cerr << "No audio captured..." << std::endl;
            return ERROR_RUNTIME;
        }
        
        constexpr std::size_t chunk = 16000;
        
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
        
        std::string output;
        if (format == "json") {
            output = json_output;
        } else if (format == "plaintext") {
            if (language == "zh" || language == "ja") {
                output = to_plaintext(json_output, false);
            } else {
                output = to_plaintext(json_output, true);
            }
        }
        
        std::cout << output << std::endl;
        
        if (copy) {
            copy_to_clipboard(output);
            //paste_clipboard();
        }
    
    } catch (const std::exception& e) {
        restore_signals();
        std::cerr << e.what() << std::endl;
        return ERROR_RUNTIME;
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
        
        // Flags
        
        else if (argument == "-c" || argument == "--copy") {
            copy = true;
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
