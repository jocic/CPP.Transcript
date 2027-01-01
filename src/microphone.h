#ifndef MICROPHONE_N
    
    #define MICROPHONE_N
    
    #include "main.h"
    
    #include <cstddef>
    #include <functional>
    #include <span>
    #include <vector>
    
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    
    // Invoked by mic_callback() with newly captured audio converted to
    // 16 kHz mono float32 samples in [-1, 1].
    using MIC_CALLBACK = std::function<void(std::span<const float> samples)>;
    
    ERROR mic_open();
    bool  mic_streaming();
    ERROR mic_callback(MIC_CALLBACK handler);
    ERROR mic_close();
    
    // Requests capture to stop; safe to call from a signal handler.
    void mic_stop();
    
    // Full-resolution mono capture (native device sample rate, float32 in
    // [-1, 1]) and that sample rate, valid after mic_close().
    std::vector<float> mic_samples();
    double             mic_sample_rate();
    
#endif // MICROPHONE_N
