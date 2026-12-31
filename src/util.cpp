#include "util.h"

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
