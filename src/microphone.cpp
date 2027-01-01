#include "microphone.h"

#include <portaudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

namespace {

constexpr double        kTargetRate      = 16000.0;
constexpr unsigned long kFramesPerBuffer = 1600;
constexpr int           kPollSleepMs     = 10;
constexpr double        kRingSeconds     = 2.0;

volatile sig_atomic_t g_mic_stop = 0;

std::mutex           g_mic_mutex;
PaStream*            g_stream        = nullptr;
bool                 g_initialized   = false;
double               g_source_rate   = 0.0;
PaSampleFormat       g_sample_format = paFloat32;

std::vector<float>   g_ring;
std::size_t          g_read  = 0;
std::size_t          g_write = 0;
std::size_t          g_size  = 0;

// Full-resolution native-rate capture for archiving (main thread only).
std::vector<float>   g_archive;

std::size_t format_stride(PaSampleFormat format) {
    
    switch (format) {
        case paFloat32: return 4;
        case paInt32:   return 4;
        case paInt24:   return 3;
        case paInt16:   return 2;
        default:        return 0;
    }
}

float sample_from_bytes(const std::uint8_t* bytes, PaSampleFormat format) {
    
    switch (format) {
        case paFloat32: {
            float sample = 0.0f;
            std::memcpy(&sample, bytes, sizeof(sample));
            return sample;
        }
        case paInt32: {
            std::int32_t sample = 0;
            std::memcpy(&sample, bytes, sizeof(sample));
            return static_cast<float>(sample) / 2147483648.0f;
        }
        case paInt24: {
            const std::int32_t raw =
                static_cast<std::int32_t>(bytes[0]) |
                (static_cast<std::int32_t>(bytes[1]) << 8) |
                (static_cast<std::int32_t>(bytes[2]) << 16);
            const std::int32_t sample = (raw & 0x800000)
                ? (raw | ~0xffffff) : raw;
            return static_cast<float>(sample) / 8388608.0f;
        }
        case paInt16: {
            std::int16_t sample = 0;
            std::memcpy(&sample, bytes, sizeof(sample));
            return static_cast<float>(sample) / 32768.0f;
        }
        default:
            return 0.0f;
    }
}

void push_samples(const void* input, std::size_t frame_count,
                  PaSampleFormat format) {
    
    const std::size_t stride = format_stride(format);
    if (stride == 0) return;
    
    const auto* bytes = static_cast<const std::uint8_t*>(input);
    
    std::lock_guard<std::mutex> lock(g_mic_mutex);
    
    if (g_ring.empty()) return;
    
    for (std::size_t i = 0; i < frame_count; i++) {
        if (g_size == g_ring.size()) {
            g_read = (g_read + 1) % g_ring.size();
            g_size--;
        }
        g_ring[g_write] = sample_from_bytes(bytes + i * stride, format);
        g_write = (g_write + 1) % g_ring.size();
        g_size++;
    }
}

std::vector<float> take_samples() {
    
    std::lock_guard<std::mutex> lock(g_mic_mutex);
    
    std::vector<float> raw;
    raw.reserve(g_size);
    
    while (g_size > 0) {
        raw.push_back(g_ring[g_read]);
        g_read = (g_read + 1) % g_ring.size();
        g_size--;
    }
    
    return raw;
}

int capture_callback(const void* input, void* /*output*/,
                     unsigned long frame_count,
                     const PaStreamCallbackTimeInfo* /*time_info*/,
                     PaStreamCallbackFlags /*status_flags*/,
                     void* /*user_data*/) {
    
    if (input != nullptr && frame_count > 0) {
        push_samples(input, static_cast<std::size_t>(frame_count),
                     g_sample_format);
    }
    
    return g_mic_stop != 0 ? paComplete : paContinue;
}

std::vector<float> to_16k_mono_float(const std::vector<float>& raw,
                                     double source_rate) {
    
    if (raw.empty() || source_rate <= 0.0) {
        return {};
    }
    
    // tinyasr requires samples in [-1, 1], even if capture had headroom.
    std::vector<float> mono(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        mono[i] = std::clamp(raw[i], -1.0f, 1.0f);
    }
    
    if (source_rate == kTargetRate) {
        return mono;
    }
    
    constexpr double pi = 3.14159265358979323846;
    constexpr int phase_steps = 256;
    
    const double ratio = source_rate / kTargetRate;
    const double cutoff_hz =
        std::min(source_rate * 0.5, kTargetRate * 0.5) * 0.92;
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
    
    std::vector<float> pcm;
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
    
    return pcm;
}

}  // namespace

void mic_stop() {
    g_mic_stop = 1;
}

std::vector<float> mic_samples() {
    return g_archive;
}

double mic_sample_rate() {
    return g_source_rate;
}

ERROR mic_open() {
    
    g_mic_stop = 0;
    g_archive.clear();
    
    {
        std::lock_guard<std::mutex> lock(g_mic_mutex);
        g_ring.clear();
        g_read  = 0;
        g_write = 0;
        g_size  = 0;
    }
    
    const PaError err = Pa_Initialize();
    if (err != paNoError) {
        std::cerr << "Initialization failed: "
                  << Pa_GetErrorText(err) << std::endl;
        return ERROR_RUNTIME;
    }
    g_initialized = true;
    
    const PaDeviceIndex device_index = Pa_GetDefaultInputDevice();
    if (device_index == paNoDevice) {
        std::cerr << "Input device not found..." << std::endl;
        mic_close();
        return ERROR_RUNTIME;
    }
    
    const PaDeviceInfo* device_info = Pa_GetDeviceInfo(device_index);
    if (device_info == nullptr) {
        std::cerr << "Device info unavailable..." << std::endl;
        mic_close();
        return ERROR_RUNTIME;
    }
    
    g_source_rate = device_info->defaultSampleRate;
    
    std::cout << "Device Name: " << device_info->name << std::endl
              << "Sample Rate " << g_source_rate << std::endl
              << "Max Input Channels: "
              << device_info->maxInputChannels << std::endl;
    
    {
        std::lock_guard<std::mutex> lock(g_mic_mutex);
        g_ring.assign(static_cast<std::size_t>(g_source_rate * kRingSeconds), 0.0f);
        g_read  = 0;
        g_write = 0;
        g_size  = 0;
    }
    
    PaStreamParameters stream_params {};
    stream_params.device                    = device_index;
    stream_params.channelCount              = 1;
    stream_params.suggestedLatency          = device_info->defaultLowInputLatency;
    stream_params.hostApiSpecificStreamInfo = nullptr;
    
    // Prefer the highest-precision format the device supports at its native rate.
    constexpr PaSampleFormat candidates[] = {
        paFloat32, paInt32, paInt24, paInt16
    };
    
    PaError stream_err = paSampleFormatNotSupported;
    
    for (const PaSampleFormat format : candidates) {
        stream_params.sampleFormat = format;
        
        if (Pa_IsFormatSupported(&stream_params, nullptr, g_source_rate)
            != paFormatIsSupported) {
            continue;
        }
        
        stream_err = Pa_OpenStream(&g_stream, &stream_params, nullptr,
            g_source_rate, kFramesPerBuffer,
            paClipOff, capture_callback, nullptr);
        
        if (stream_err == paNoError) {
            g_sample_format = format;
            break;
        }
    }
    
    if (stream_err != paNoError) {
        std::cerr << "Couln't open stream: "
                  << Pa_GetErrorText(stream_err) << std::endl;
        mic_close();
        return ERROR_RUNTIME;
    }
    
    stream_err = Pa_StartStream(g_stream);
    if (stream_err != paNoError) {
        std::cerr << "Coulnd't start stream: "
                  << Pa_GetErrorText(stream_err) << std::endl;
        mic_close();
        return ERROR_RUNTIME;
    }
    
    return ERROR_NONE;
}

bool mic_streaming() {
    
    return g_initialized && g_stream != nullptr &&
           g_mic_stop == 0 && Pa_IsStreamActive(g_stream) == 1;
}

ERROR mic_callback(MIC_CALLBACK handler) {
    
    const auto raw = take_samples();
    
    if (!raw.empty()) {
        if (!handler) {
            return ERROR_RUNTIME;
        }
        
        g_archive.insert(g_archive.end(), raw.begin(), raw.end());
        
        const auto pcm = to_16k_mono_float(raw, g_source_rate);
        if (!pcm.empty()) {
            handler(pcm);
        }
        
        return ERROR_NONE;
    }
    
    if (!mic_streaming()) {
        return ERROR_NONE;
    }
    
    std::this_thread::sleep_for(std::chrono::milliseconds(kPollSleepMs));
    
    return ERROR_NONE;
}

ERROR mic_close() {
    
    ERROR ret = ERROR_NONE;
    
    if (g_stream != nullptr) {
        const PaError err = Pa_CloseStream(g_stream);
        g_stream = nullptr;
        if (err != paNoError) {
            std::cerr << "Couldn't close stream: "
                      << Pa_GetErrorText(err) << std::endl;
            ret = ERROR_RUNTIME;
        }
    }
    
    if (g_initialized) {
        const PaError err = Pa_Terminate();
        g_initialized = false;
        if (err != paNoError) {
            std::cerr << "Termination failed: "
                      << Pa_GetErrorText(err) << std::endl;
            ret = ERROR_RUNTIME;
        }
    }
    
    {
        std::lock_guard<std::mutex> lock(g_mic_mutex);
        g_ring.clear();
        g_read  = 0;
        g_write = 0;
        g_size  = 0;
    }
    
    return ret;
}
