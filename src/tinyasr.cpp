#include <transcript/tinyasr.hpp>

#include <array>
#include <cstring>
#include <fstream>
#include <iterator>

namespace transcript {
namespace {

constexpr std::size_t kErrorLength = 1024;

[[noreturn]] void fail(const char* what, const char* err) {
    throw Error(err != nullptr && err[0] != '\0'
                    ? std::string(what) + ": " + err
                    : std::string(what));
}

}  // namespace

std::vector<std::uint8_t> read_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw Error("Failed to read file: " + path.string());

    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>{in},
                                    std::istreambuf_iterator<char>{}};
    if (bytes.empty() || in.bad()) throw Error("Failed to read file: " + path.string());
    return bytes;
}

std::vector<float> read_pcm(const std::filesystem::path& path) {
    const auto bytes = read_bytes(path);
    const std::size_t count = bytes.size() / sizeof(float);
    std::vector<float> samples(count);
    if (count != 0) std::memcpy(samples.data(), bytes.data(), count * sizeof(float));
    return samples;
}

Models::Models(tinyasr_models* handle) noexcept
    : handle_{handle, &tinyasr_free} {}

Models Models::from_files(const std::filesystem::path& asr_path,
                          const std::filesystem::path& vad_path) {
    std::array<char, kErrorLength> err{};
    const std::string asr = asr_path.string();
    const std::string vad = vad_path.string();
    tinyasr_models* handle = tinyasr_load_file(asr.c_str(), vad.c_str(),
                                               err.data(), err.size());
    if (!handle) fail("tinyasr_load_file failed", err.data());
    return Models{handle};
}

Models Models::from_memory(std::span<const std::uint8_t> asr,
                           std::span<const std::uint8_t> vad) {
    std::array<char, kErrorLength> err{};
    tinyasr_models* handle = tinyasr_load(asr.data(), asr.size(),
                                          vad.data(), vad.size(),
                                          err.data(), err.size());
    if (!handle) fail("tinyasr_load failed", err.data());
    return Models{handle};
}

std::vector<std::string> Models::languages() const {
    std::vector<std::string> result;
    const std::uint32_t count = tinyasr_lang_count(handle_.get());
    result.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (const char* code = tinyasr_lang(handle_.get(), i)) result.emplace_back(code);
    }
    return result;
}

std::uint32_t Models::chunk_ms() const noexcept {
    return tinyasr_chunk_ms(handle_.get());
}

void Models::set_threads(std::uint32_t threads) noexcept {
    tinyasr_set_threads(handle_.get(), threads);
}

void Models::set_paragraph(std::span<const std::uint8_t> para) {
    std::array<char, kErrorLength> err{};
    if (!tinyasr_set_para(handle_.get(), para.data(), para.size(), err.data(), err.size())) {
        fail("tinyasr_set_para failed", err.data());
    }
}

void Models::set_paragraph_file(const std::filesystem::path& para_path) {
    std::array<char, kErrorLength> err{};
    const std::string path = para_path.string();
    if (!tinyasr_set_para_file(handle_.get(), path.c_str(), err.data(), err.size())) {
        fail("tinyasr_set_para_file failed", err.data());
    }
}

File::File(const Models& models, std::string_view lang, std::uint32_t beam)
    : models_(&models), handle_{nullptr, &tinyasr_file_free} {
    std::array<char, kErrorLength> err{};
    std::string code(lang);
    handle_.reset(tinyasr_file_new(models.native(), code.c_str(), beam,
                                   err.data(), err.size()));
    if (!handle_) fail("tinyasr_file_new failed", err.data());
}

File::~File() = default;

void File::set_context(std::string_view title, std::string_view description,
                       std::string_view caption, float score) {
    std::string t(title), d(description), c(caption);
    tinyasr_file_set_context(handle_.get(), t.c_str(), d.c_str(), c.c_str(), score);
}

void File::push(std::span<const float> pcm) noexcept {
    tinyasr_file_push(handle_.get(), pcm.data(), pcm.size());
}

void File::finish() noexcept {
    tinyasr_file_finish(handle_.get());
}

std::optional<std::string> File::next() {
    if (const char* json = tinyasr_file_next(handle_.get())) return std::string(json);
    return std::nullopt;
}

const char* File::language() const noexcept {
    return tinyasr_file_lang(handle_.get());
}

float File::progress() const noexcept {
    return tinyasr_file_progress(handle_.get());
}

float File::position() const noexcept {
    return tinyasr_file_position(handle_.get());
}

Session::Session(const Models& models, std::string_view lang, std::uint32_t beam,
                 int low_cpu, Clock clock)
    : models_(&models), handle_{nullptr, &tinyasr_session_free} {
    std::array<char, kErrorLength> err{};
    std::string code(lang);
    handle_.reset(tinyasr_session_new(models.native(), code.c_str(), clock, beam,
                                      low_cpu, err.data(), err.size()));
    if (!handle_) fail("tinyasr_session_new failed", err.data());
}

Session::~Session() = default;

void Session::set_context(std::string_view title, std::string_view description,
                          std::string_view caption, float score) {
    std::string t(title), d(description), c(caption);
    tinyasr_session_set_context(handle_.get(), t.c_str(), d.c_str(), c.c_str(), score);
}

std::optional<std::string> Session::push(std::span<const float> pcm) {
    if (const char* json = tinyasr_session_push(handle_.get(), pcm.data(), pcm.size())) {
        return std::string(json);
    }
    return std::nullopt;
}

std::optional<std::string> Session::finish() {
    if (const char* json = tinyasr_session_finish(handle_.get())) return std::string(json);
    return std::nullopt;
}

const char* Session::language() const noexcept {
    return tinyasr_session_lang(handle_.get());
}

LanguageId::LanguageId(std::span<const std::uint8_t> model)
    : handle_{tinylid_load(model.data(), model.size()), &tinylid_free} {
    if (!handle_) throw Error("tinylid_load failed");
}

LanguageId LanguageId::from_file(const std::filesystem::path& path) {
    const auto bytes = read_bytes(path);
    return LanguageId{bytes};
}

void LanguageId::set_vad(std::span<const std::uint8_t> vad) {
    if (tinylid_set_vad(handle_.get(), vad.data(), vad.size()) != 0) {
        throw Error("tinylid_set_vad failed");
    }
}

void LanguageId::set_threads(std::uint32_t threads) noexcept {
    tinylid_set_threads(handle_.get(), threads);
}

std::vector<std::string> LanguageId::languages() const {
    std::vector<std::string> result;
    const std::uint32_t count = tinylid_num_languages(handle_.get());
    result.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (const char* code = tinylid_language(handle_.get(), i)) result.emplace_back(code);
    }
    return result;
}

std::optional<LanguageId::Detection> LanguageId::detect(
    std::span<const float> audio, std::string_view candidates,
    std::uint32_t sample_rate, bool exact) const {
    std::string list(candidates);
    std::array<char, 32> lang{};
    float probability = 0.0f;
    const int32_t status = tinylid_detect(
        handle_.get(), audio.data(), audio.size(),
        list.empty() ? nullptr : list.c_str(),
        lang.data(), lang.size(), &probability);
    if (status < 0) throw Error("tinylid_detect failed");
    if (status == 0) return std::nullopt;
    return Detection{std::string(lang.data()), probability};
}

}  // namespace transcript
