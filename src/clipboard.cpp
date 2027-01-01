#include "clipboard.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

bool tool_exists(const char* name) {
    const char* path = std::getenv("PATH");
    if (path == nullptr) return false;
    std::string dirs(path);
    std::size_t start = 0;
    while (start <= dirs.size()) {
        const std::size_t end = dirs.find(':', start);
        const std::string dir = dirs.substr(start, end == std::string::npos ? end : end - start);
        const std::string full = (dir.empty() ? "." : dir) + "/" + name;
        if (::access(full.c_str(), X_OK) == 0) return true;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return false;
}

bool run_tool(const std::vector<std::string>& args, const std::string& input) {
    int fds[2];
    if (::pipe(fds) != 0) return false;

    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(fds[0]);
        ::close(fds[1]);
        return false;
    }
    if (pid == 0) {
        ::dup2(fds[0], STDIN_FILENO);
        ::close(fds[0]);
        ::close(fds[1]);
        const int devnull = ::open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            ::dup2(devnull, STDOUT_FILENO);
            ::dup2(devnull, STDERR_FILENO);
            ::close(devnull);
        }
        ::execvp(args[0].c_str(), argv.data());
        ::_exit(127);
    }
    ::close(fds[0]);

    // Ignore SIGPIPE in case the child exits early.
    struct sigaction ignore {}, old_pipe {};
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    sigaction(SIGPIPE, &ignore, &old_pipe);

    std::size_t written = 0;
    while (written < input.size()) {
        const ssize_t n = ::write(fds[1], input.data() + written, input.size() - written);
        if (n > 0) {
            written += static_cast<std::size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    ::close(fds[1]);
    sigaction(SIGPIPE, &old_pipe, nullptr);

    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool send_paste_xtest() {
    void* x11 = ::dlopen("libX11.so.6", RTLD_LAZY);
    void* xtst = ::dlopen("libXtst.so.6", RTLD_LAZY);
    if (x11 == nullptr || xtst == nullptr) {
        if (x11) ::dlclose(x11);
        if (xtst) ::dlclose(xtst);
        return false;
    }

    using OpenDisplayFn = struct _XDisplay* (*)(const char*);
    using StringToKeysymFn = unsigned long (*)(const char*);
    using KeysymToKeycodeFn = unsigned char (*)(struct _XDisplay*, unsigned long);
    using FakeKeyEventFn = int (*)(struct _XDisplay*, unsigned int, int, unsigned long);
    using FlushFn = int (*)(struct _XDisplay*);
    using CloseDisplayFn = int (*)(struct _XDisplay*);

    auto open_display = reinterpret_cast<OpenDisplayFn>(::dlsym(x11, "XOpenDisplay"));
    auto string_to_keysym = reinterpret_cast<StringToKeysymFn>(::dlsym(x11, "XStringToKeysym"));
    auto keysym_to_keycode = reinterpret_cast<KeysymToKeycodeFn>(::dlsym(x11, "XKeysymToKeycode"));
    auto fake_key = reinterpret_cast<FakeKeyEventFn>(::dlsym(xtst, "XTestFakeKeyEvent"));
    auto flush = reinterpret_cast<FlushFn>(::dlsym(x11, "XFlush"));
    auto close_display = reinterpret_cast<CloseDisplayFn>(::dlsym(x11, "XCloseDisplay"));

    bool ok = false;
    if (open_display && string_to_keysym && keysym_to_keycode && fake_key && flush && close_display) {
        struct _XDisplay* display = open_display(nullptr);
        if (display != nullptr) {
            const unsigned char ctrl = keysym_to_keycode(display, string_to_keysym("Control_L"));
            const unsigned char v = keysym_to_keycode(display, string_to_keysym("v"));
            if (ctrl != 0 && v != 0) {
                fake_key(display, ctrl, 1, 0);
                fake_key(display, v, 1, 0);
                fake_key(display, v, 0, 0);
                fake_key(display, ctrl, 0, 0);
                flush(display);
                ok = true;
            }
            close_display(display);
        }
    }
    ::dlclose(xtst);
    ::dlclose(x11);
    return ok;
}

}  // namespace

void copy_to_clipboard(const std::string &text) {
    if (text.empty()) return;

    const bool wayland = std::getenv("WAYLAND_DISPLAY") != nullptr;
    if (wayland && tool_exists("wl-copy")) {
        if (run_tool({"wl-copy"}, text)) return;
    }
    if (tool_exists("xclip")) {
        if (run_tool({"xclip", "-selection", "clipboard"}, text)) return;
    }
    if (tool_exists("xsel")) {
        if (run_tool({"xsel", "--clipboard", "--input"}, text)) return;
    }
    if (tool_exists("wl-copy")) {
        run_tool({"wl-copy"}, text);
    }
}

void paste_clipboard(void) {
    // Give the clipboard owner / focused window a moment to settle.
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    const bool wayland = std::getenv("WAYLAND_DISPLAY") != nullptr;
    if (wayland && tool_exists("wtype")) {
        if (run_tool({"wtype", "-M", "ctrl", "v", "-m", "ctrl"}, "")) return;
    }
    if (tool_exists("ydotool")) {
        if (run_tool({"ydotool", "key", "29:1", "47:1", "47:0", "29:0"}, "")) return;
    }
    if (tool_exists("xdotool")) {
        if (run_tool({"xdotool", "key", "--clearmodifiers", "ctrl+v"}, "")) return;
    }
    send_paste_xtest();
}
