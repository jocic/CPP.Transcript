#include "microphone.h"

#include <portaudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

namespace {

constexpr double        kTargetRate     = 16000.0;
constexpr unsigned long kFramesPerBuffer = 1600;
constexpr int           kPollSleepMs    = 10;
constexpr double        kRingSeconds    = 2.0;

volatile sig_atomic_t g_mic_stop = 0;

std::mutex            g_mic_mutex;
PaStream*             g_stream      = nullptr;
bool                  g_initialized = false;
double                g_source_rate = 0.0;

std::vector<int16_t>  g_ring;
std::size_t           g_read  = 0;
std::size_t           g_write = 0;
std::size_t           g_size  = 0;

void push_samples(const int16_t* samples, std::size_t count) {
    
    std::lock_guard<std::mutex> lock(g_mic_mutex);
    
    if (g_ring.empty()) return;
    
    for (std::size_t i = 0; i < count; i++) {
        if (g_size == g_ring.size()) {
            g_read = (g_read + 1) % g_ring.size();
            g_size--;
        }
        g_ring[g_write] = samples[i];
        g_write = (g_write + 1) % g_ring.size();
        g_size++;
    }
}

std::vector<int16_t> take_samples() {
    
    std::lock_guard<std::mutex> lock(g_mic_mutex);
    
    std::vector<int16_t> raw;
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
        push_samples(static_cast<const int16_t*>(input),
                     static_cast<std::size_t>(frame_count));
    }
    
    return g_mic_stop != 0 ? paComplete : paContinue;
}

std::vector<float> to_16k_mono_float(const std::vector<int16_t>& raw,
                                     double source_rate) {
    
    std::vector<float> mono;
    mono.reserve(raw.size());
    
    for (const int16_t sample : raw) {
        mono.push_back(static_cast<float>(sample) / 32768.0f);
    }
    
    if (source_rate == kTargetRate || mono.empty()) {
        return mono;
    }
    
    if (source_rate <= 0.0) {
        return {};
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

ERROR mic_open() {
    
    g_mic_stop = 0;
    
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
        g_ring.assign(static_cast<std::size_t>(g_source_rate * kRingSeconds), 0);
        g_read  = 0;
        g_write = 0;
        g_size  = 0;
    }
    
    PaStreamParameters stream_params {};
    stream_params.device                    = device_index;
    stream_params.channelCount              = 1;
    stream_params.sampleFormat              = paInt16;
    stream_params.suggestedLatency          = device_info->defaultLowInputLatency;
    stream_params.hostApiSpecificStreamInfo = nullptr;
    
    PaError stream_err = Pa_OpenStream(&g_stream, &stream_params, nullptr,
        g_source_rate, kFramesPerBuffer,
        paNoFlag, capture_callback, nullptr);
    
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
