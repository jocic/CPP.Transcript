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
