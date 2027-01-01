#ifndef CLIPBOARD_H

    #define CLIPBOARD_H

    #include <string>

    void copy_to_clipboard(const std::string &text);
    void paste_clipboard(void);

#endif // CLIPBOARD_H
