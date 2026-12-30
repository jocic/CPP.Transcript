#ifndef MAIN_H

#define MAIN_H

typedef enum {
    OPTION_NONE       = 0,
    OPTION_TRANSCRIBE = 1,
    OPTION_CODES      = 2,
    OPTION_HELP       = 3,
} OPTION;

typedef enum {
    PARAMETER_NONE     = 0,
    PARAMETER_LANGUAGE = 1,
    PARAMETER_FILE     = 2,
} PARAMETER;

void print_help(void);
void print_languages(void);
int transcribe(std::string &file, std::string &language);

#endif // MAIN_H
