#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <tinyasr.h>
#include <tinylid.h>

namespace transcript {

// Thrown when a tinyasr C API call or an input file fails.
class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Reads a whole file in binary mode; throws Error if it cannot be read or is empty.
std::vector<std::uint8_t> read_bytes(const std::filesystem::path& path);

// Reads raw mono float32 PCM (trailing bytes that are not a complete float are ignored).
std::vector<float> read_pcm(const std::filesystem::path& path);

// Owns a tinyasr_models instance. Any File or Session created from it must be
// destroyed before the Models object.
class Models {
public:
    static std::uint32_t version() noexcept { return tinyasr_version(); }

    // from_files streams the model from disk (tinyasr_load_file); from_memory
    // takes copies of the provided buffers (tinyasr_load).
    static Models from_files(const std::filesystem::path& asr_path,
                             const std::filesystem::path& vad_path);
    static Models from_memory(std::span<const std::uint8_t> asr,
                              std::span<const std::uint8_t> vad);

    Models(const Models&) = delete;
    Models& operator=(const Models&) = delete;
    Models(Models&&) noexcept = default;
    Models& operator=(Models&&) noexcept = default;
    ~Models() = default;

    tinyasr_models* native() noexcept { return handle_.get(); }
    const tinyasr_models* native() const noexcept { return handle_.get(); }
    explicit operator bool() const noexcept { return handle_ != nullptr; }

    std::vector<std::string> languages() const;
    std::uint32_t chunk_ms() const noexcept;

    void set_threads(std::uint32_t threads) noexcept;
    void set_paragraph(std::span<const std::uint8_t> para);
    void set_paragraph_file(const std::filesystem::path& para_path);

private:
    explicit Models(tinyasr_models* handle) noexcept;

    std::unique_ptr<tinyasr_models, decltype(&tinyasr_free)> handle_{nullptr, &tinyasr_free};
};

// A recorded file fed to tinyasr in chunks; returns JSON arrays of
// {"text", "start", "end"} segments via next(). Must not outlive its Models.
class File {
public:
    // beam: 0 = default (4), 1 = greedy (fastest).
    File(const Models& models, std::string_view lang, std::uint32_t beam = 0);
    ~File();

    File(const File&) = delete;
    File& operator=(const File&) = delete;
    File(File&&) = delete;
    File& operator=(File&&) = delete;

    void set_context(std::string_view title, std::string_view description,
                     std::string_view caption, float score = 0.0f);
    void push(std::span<const float> pcm) noexcept;
    void finish() noexcept;
    std::optional<std::string> next();

    const char* language() const noexcept;
    float progress() const noexcept;
    float position() const noexcept;

    tinyasr_file* native() noexcept { return handle_.get(); }
    const tinyasr_file* native() const noexcept { return handle_.get(); }

private:
    const Models* models_;
    std::unique_ptr<tinyasr_file, decltype(&tinyasr_file_free)> handle_;
};

// Live/streaming recognition; push() and finish() return JSON arrays of events.
// Must not outlive its Models.
class Session {
public:
    using Clock = double (*)();

    Session(const Models& models, std::string_view lang, std::uint32_t beam = 0,
            int low_cpu = 0, Clock clock = nullptr);
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) = delete;
    Session& operator=(Session&&) = delete;

    void set_context(std::string_view title, std::string_view description,
                     std::string_view caption, float score = 0.0f);
    std::optional<std::string> push(std::span<const float> pcm);
    std::optional<std::string> finish();

    const char* language() const noexcept;

    tinyasr_session* native() noexcept { return handle_.get(); }
    const tinyasr_session* native() const noexcept { return handle_.get(); }

private:
    const Models* models_;
    std::unique_ptr<tinyasr_session, decltype(&tinyasr_session_free)> handle_;
};

// Optional language identification (tinylid, in the same static library).
class LanguageId {
public:
    struct Detection {
        std::string language;
        float probability;
    };

    explicit LanguageId(std::span<const std::uint8_t> model);
    static LanguageId from_file(const std::filesystem::path& path);

    LanguageId(const LanguageId&) = delete;
    LanguageId& operator=(const LanguageId&) = delete;
    LanguageId(LanguageId&&) noexcept = default;
    LanguageId& operator=(LanguageId&&) noexcept = default;
    ~LanguageId() = default;

    void set_vad(std::span<const std::uint8_t> vad);
    void set_threads(std::uint32_t threads) noexcept;

    std::vector<std::string> languages() const;

    // Returns nullopt when no speech is detected or none of the candidates are known.
    // candidates: comma-separated codes; empty means all languages the model knows.
    std::optional<Detection> detect(std::span<const float> audio,
                                    std::string_view candidates = {},
                                    std::uint32_t sample_rate = 16000,
                                    bool exact = false) const;

    TinylidModel* native() noexcept { return handle_.get(); }
    const TinylidModel* native() const noexcept { return handle_.get(); }

private:
    std::unique_ptr<TinylidModel, decltype(&tinylid_free)> handle_{nullptr, &tinylid_free};
};

}  // namespace transcript
