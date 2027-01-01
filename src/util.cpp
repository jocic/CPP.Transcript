#include "util.h"

#include <transcript/tinyasr.hpp>

#include <algorithm>
#include <exception>
#include <iostream>
#include <span>

void to_lowercase(std::string &s) {
    
    for (char &c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = ((c - 'A') + 'a');
        }
    }
}

void to_uppercase(std::string &s) {
    
    for (char &c : s) {
        if (c >= 'a' && c <= 'z') {
            c = ((c - 'a') + 'A');
        }
    }
}

std::string to_plaintext(std::string &json, bool space_out = true) {
    
    std::string output = "";
    std::string substr = "";
    
    bool needle_found = false;
    
    for (int i = -1, j = 0; j < json.size(); j++) {
        
        if (json[j] == '"') {
            
            if (i == -1) {
                i = j + 1;
            } else {
                
                substr = std::string(json.begin() + i, json.begin() + j);
                
                if (needle_found) {
                    output += (space_out ? (substr + " ") : substr);
                    needle_found = false;
                } else if (substr == "text") {
                    needle_found = true;
                }
                
                i = -1;
            }
        }
    }

    if (!output.empty()) {
        output.pop_back();
    }

    return output;
}

std::string transcribe_pcm(const std::vector<float> &pcm,
    const std::string &model_path,
    const std::string &sillero_path,
    const std::string &language,
    const std::string &format) {
    
    try {
        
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
        
        return output;
    
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
    
    return "";
}
