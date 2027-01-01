#ifndef UTIL_H
    
    #define UTIL_H
    
    #include <iostream>
    #include <string>
    #include <vector>
    
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    
    void to_lowercase(std::string &s);
    void to_uppercase(std::string &s);
    
    std::string to_plaintext(std::string &json, bool space_out);
    
    // Transcribes 16 kHz mono float32 PCM with tinyasr, prints the result in
    // "json" or "plaintext" format, and optionally copies it to the clipboard.
    // Returns false on failure.
    std::string transcribe_pcm(const std::vector<float> &pcm,
                        const std::string &model_path,
                        const std::string &sillero_path,
                        const std::string &language,
                        const std::string &format);

#endif // UTIL_H
