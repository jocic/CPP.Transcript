#ifndef MAIN_H
    
    #define MAIN_H
    
    #define VERSION "1.0.0"
    
    #include <iostream>
    #include <vector>
    
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    
    typedef struct {
        std::vector<int16_t> buffer;
        size_t length;
        size_t pointer;
    } AUDIO_DATA;
    
    typedef enum {
        OPTION_NONE       = 0,
        OPTION_HELP       = 1,
        OPTION_VERSION    = 2,
        OPTION_TRANSCRIBE = 3
    } OPTION;
    
    typedef enum {
        FORMAT_NONE      = 0,
        FORMAT_JSON      = 1,
        FORMAT_PLAINTEXT = 2
    } FORMAT;
    
    typedef enum {
        ERROR_NONE     = 0,
        ERROR_FILE     = 1,
        ERROR_LANGUAGE = 2,
        ERROR_SILLERO  = 3,
        ERROR_MODEL    = 4,
        ERROR_RUNTIME  = 5
    } ERROR;
    
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////

    ERROR print_help(void);
    ERROR print_version(void);
    ERROR transcribe(void);
    
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////
    
    ERROR __transcribe_FILE(void);
    ERROR __transcribe_LIVE(void);

#endif // MAIN_H
