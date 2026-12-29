#include "core/persistence.h"

#include "core/binary_reader.h"
#include "core/data_locator.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
#endif

namespace epic::core {
namespace {

namespace fs = std::filesystem;

// A small strict JSON reader is kept here instead of making core depend on the
// game/scenario library. Only ASCII strings are needed by this file format;
// rejecting other strings also prevents ambiguous initials/mode names.
enum class JsonType { null, boolean, number, string, array, object };

struct JsonValue {
    JsonType type = JsonType::null;
    bool boolean = false;
    std::string text;
    std::vector<JsonValue> elements;
    std::vector<std::pair<std::string, JsonValue>> members;

    const JsonValue* find(const std::string_view key) const noexcept {
        if (type != JsonType::object) {
            return nullptr;
        }
        for (const auto& [candidate, value] : members) {
            if (candidate == key) {
                return &value;
            }
        }
        return nullptr;
    }
};

class JsonParser {
public:
    JsonParser(const std::string_view input, const std::uint64_t maximum_bytes)
        : input_(input) {
        if (input.size() > maximum_bytes) {
            fail("JSON file exceeds its byte limit");
        }
    }

    JsonValue run() {
        skip_space();
        auto result = value(0);
        skip_space();
        if (position_ != input_.size()) {
            fail("trailing characters");
        }
        return result;
    }

private:
    [[noreturn]] void fail(const std::string& message) const {
        throw std::invalid_argument("Persistence JSON byte " + std::to_string(position_) + ": " + message);
    }

    void skip_space() noexcept {
        while (position_ < input_.size()) {
            const char value = input_[position_];
            if (value != ' ' && value != '\t' && value != '\r' && value != '\n') {
                break;
            }
            ++position_;
        }
    }

    bool consume(const char expected) noexcept {
        if (position_ < input_.size() && input_[position_] == expected) {
            ++position_;
            return true;
        }
        return false;
    }

    void literal(const std::string_view expected) {
        if (input_.substr(position_, expected.size()) != expected) {
            fail("invalid literal");
        }
        position_ += expected.size();
    }

    void node() {
        if (++nodes_ > 4096U) {
            fail("node limit exceeded");
        }
    }

    static int hex(const char value) noexcept {
        if (value >= '0' && value <= '9') return value - '0';
        if (value >= 'a' && value <= 'f') return value - 'a' + 10;
        if (value >= 'A' && value <= 'F') return value - 'A' + 10;
        return -1;
    }

    std::uint16_t unicode_unit() {
        if (position_ + 4U > input_.size()) {
            fail("truncated Unicode escape");
        }
        std::uint16_t result = 0;
        for (unsigned index = 0; index < 4; ++index) {
            const int digit = hex(input_[position_++]);
            if (digit < 0) {
                fail("invalid Unicode escape");
            }
            result = static_cast<std::uint16_t>(result * 16U + static_cast<unsigned>(digit));
        }
        return result;
    }

    std::string string() {
        if (!consume('"')) {
            fail("expected string");
        }
        std::string result;
        while (position_ < input_.size()) {
            const unsigned char value = static_cast<unsigned char>(input_[position_++]);
            if (value == '"') {
                return result;
            }
            if (value < 0x20U || value >= 0x80U) {
                fail("non-ASCII or control byte in string");
            }
            if (value != '\\') {
                result.push_back(static_cast<char>(value));
            } else {
                if (position_ >= input_.size()) {
                    fail("truncated escape");
                }
                const char escape = input_[position_++];
                switch (escape) {
                case '"': result.push_back('"'); break;
                case '\\': result.push_back('\\'); break;
                case '/': result.push_back('/'); break;
                case 'b': result.push_back('\b'); break;
                case 'f': result.push_back('\f'); break;
                case 'n': result.push_back('\n'); break;
                case 'r': result.push_back('\r'); break;
                case 't': result.push_back('\t'); break;
                case 'u': {
                    const std::uint16_t codepoint = unicode_unit();
                    // All schema strings are ASCII. In particular, do not
                    // normalize Unicode look-alikes into initials.
                    if (codepoint == 0 || codepoint > 0x7fU) {
                        fail("non-ASCII Unicode escape");
                    }
                    result.push_back(static_cast<char>(codepoint));
                    break;
                }
                default: fail("unknown escape");
                }
            }
            if (result.size() > 128U) {
                fail("string limit exceeded");
            }
        }
        fail("unterminated string");
    }

    JsonValue number() {
        const std::size_t start = position_;
        consume('-');
        if (position_ >= input_.size()) {
            fail("truncated number");
        }
        if (consume('0')) {
            if (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                fail("leading zero");
            }
        } else {
            if (input_[position_] < '1' || input_[position_] > '9') {
                fail("expected value");
            }
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                ++position_;
            }
        }
        if (consume('.')) {
            if (position_ >= input_.size() || input_[position_] < '0' || input_[position_] > '9') {
                fail("fraction requires a digit");
            }
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                ++position_;
            }
        }
        if (position_ < input_.size() && (input_[position_] == 'e' || input_[position_] == 'E')) {
            ++position_;
            if (position_ < input_.size() && (input_[position_] == '+' || input_[position_] == '-')) {
                ++position_;
            }
            if (position_ >= input_.size() || input_[position_] < '0' || input_[position_] > '9') {
                fail("exponent requires a digit");
            }
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                ++position_;
            }
        }
        JsonValue result;
        result.type = JsonType::number;
        result.text = std::string(input_.substr(start, position_ - start));
        return result;
    }

    JsonValue array(const std::size_t depth) {
        consume('[');
        JsonValue result;
        result.type = JsonType::array;
        skip_space();
        if (consume(']')) {
            return result;
        }
        while (true) {
            if (result.elements.size() >= 128U) {
                fail("array element limit exceeded");
            }
            skip_space();
            result.elements.push_back(value(depth + 1U));
            skip_space();
            if (consume(']')) {
                return result;
            }
            if (!consume(',')) {
                fail("expected ',' or ']'");
            }
        }
    }

    JsonValue object(const std::size_t depth) {
        consume('{');
        JsonValue result;
        result.type = JsonType::object;
        skip_space();
        if (consume('}')) {
            return result;
        }
        while (true) {
            if (result.members.size() >= 128U) {
                fail("object member limit exceeded");
            }
            skip_space();
            std::string key = string();
            if (result.find(key) != nullptr) {
                fail("duplicate object key");
            }
            skip_space();
            if (!consume(':')) {
                fail("expected ':'");
            }
            skip_space();
            result.members.emplace_back(std::move(key), value(depth + 1U));
            skip_space();
            if (consume('}')) {
                return result;
            }
            if (!consume(',')) {
                fail("expected ',' or '}'");
            }
        }
    }

    JsonValue value(const std::size_t depth) {
        if (depth > 16U) {
            fail("nesting limit exceeded");
        }
        node();
        if (position_ >= input_.size()) {
            fail("expected value");
        }
        switch (input_[position_]) {
        case 'n': {
            literal("null");
            return JsonValue{};
        }
        case 't': {
            literal("true");
            JsonValue result;
            result.type = JsonType::boolean;
            result.boolean = true;
            return result;
        }
        case 'f': {
            literal("false");
            JsonValue result;
            result.type = JsonType::boolean;
            return result;
        }
        case '"': {
            JsonValue result;
            result.type = JsonType::string;
            result.text = string();
            return result;
        }
        case '[': return array(depth);
        case '{': return object(depth);
        default: return number();
        }
    }

    std::string_view input_;
    std::size_t position_ = 0;
    std::size_t nodes_ = 0;
};

JsonValue parse_json(const std::string_view input, const std::uint64_t maximum_bytes) {
    return JsonParser(input, maximum_bytes).run();
}

void expect_type(const JsonValue& value, const JsonType type, const std::string_view description) {
    if (value.type != type) {
        throw std::invalid_argument("Persistence JSON field is not " + std::string(description));
    }
}

std::uint64_t unsigned_integer(const JsonValue& value, const std::string_view field) {
    expect_type(value, JsonType::number, "an unsigned integer");
    std::uint64_t result = 0;
    const auto parsed = std::from_chars(value.text.data(), value.text.data() + value.text.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value.text.data() + value.text.size()) {
        throw std::invalid_argument("Persistence JSON field is not an unsigned 64-bit integer: " +
                                    std::string(field));
    }
    return result;
}

bool boolean(const JsonValue& value, const std::string_view field) {
    expect_type(value, JsonType::boolean, "a boolean");
    static_cast<void>(field);
    return value.boolean;
}

const std::string& string_value(const JsonValue& value, const std::string_view field) {
    expect_type(value, JsonType::string, "a string");
    static_cast<void>(field);
    return value.text;
}

void expect_members(const JsonValue& value, const std::set<std::string_view>& allowed) {
    expect_type(value, JsonType::object, "an object");
    for (const auto& [key, member] : value.members) {
        static_cast<void>(member);
        if (allowed.find(key) == allowed.end()) {
            throw std::invalid_argument("Unknown persistence JSON field: " + key);
        }
    }
}

const JsonValue& required(const JsonValue& object, const std::string_view key) {
    const auto* value = object.find(key);
    if (value == nullptr) {
        throw std::invalid_argument("Missing persistence JSON field: " + std::string(key));
    }
    return *value;
}

std::string json_quote(const std::string_view value) {
    std::string result;
    result.push_back('"');
    for (const unsigned char character : value) {
        switch (character) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\b': result += "\\b"; break;
        case '\f': result += "\\f"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            if (character < 0x20U || character >= 0x80U) {
                throw std::invalid_argument("Persistence JSON strings must be printable ASCII");
            }
            result.push_back(static_cast<char>(character));
            break;
        }
    }
    result.push_back('"');
    return result;
}

void check_table(const int table) {
    if (table < 1 || table > persistence_table_count) {
        throw std::invalid_argument("Persistence table must be in 1..13");
    }
}

fs::path absolute_normal(const fs::path& path) {
    std::error_code error;
    auto absolute = fs::absolute(path, error);
    if (error) {
        throw std::runtime_error("Cannot resolve persistence path " + path.string() + ": " + error.message());
    }
    return absolute.lexically_normal();
}

fs::path normalized_absolute(const fs::path& path) {
    const auto absolute = absolute_normal(path);
    std::error_code error;
    auto canonical = fs::weakly_canonical(absolute, error);
    if (error) {
        throw std::runtime_error("Cannot canonicalize persistence path " + path.string() + ": " +
                                 error.message());
    }
    return canonical;
}

fs::file_status path_status(const fs::path& path) {
    std::error_code error;
    const auto status = fs::symlink_status(path, error);
    if (error == std::errc::no_such_file_or_directory) {
        return fs::file_status(fs::file_type::not_found);
    }
    if (error) {
        throw std::runtime_error("Cannot inspect persistence path " + path.string() + ": " + error.message());
    }
    return status;
}

[[maybe_unused]] bool path_exists_including_symlink(const fs::path& path) {
    const auto status = path_status(path);
    return status.type() != fs::file_type::not_found && status.type() != fs::file_type::none;
}

void reject_symlink(const fs::path& path) {
    if (fs::is_symlink(path_status(path))) {
        throw std::invalid_argument("Persistence path cannot be a symbolic link: " + path.string());
    }
}

bool component_equal(const fs::path& left, const fs::path& right) {
#ifdef _WIN32
    const auto& left_native = left.native();
    const auto& right_native = right.native();
    const int comparison = CompareStringOrdinal(left_native.c_str(), -1, right_native.c_str(), -1, TRUE);
    if (comparison == 0) {
        throw std::runtime_error("Cannot compare native Windows persistence paths");
    }
    return comparison == CSTR_EQUAL;
#else
    return left == right;
#endif
}

std::string read_bounded(const fs::path& path, const std::uint64_t maximum_bytes) {
    const auto bytes = read_file_bytes(path, maximum_bytes);
    if (bytes.empty()) {
        return {};
    }
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

#ifdef _WIN32
class ScopedHandle {
public:
    explicit ScopedHandle(HANDLE value = INVALID_HANDLE_VALUE) : value_(value) {}
    ~ScopedHandle() { reset(); }
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;

    HANDLE get() const noexcept { return value_; }
    bool valid() const noexcept { return value_ != INVALID_HANDLE_VALUE; }
    HANDLE release() noexcept {
        const HANDLE result = value_;
        value_ = INVALID_HANDLE_VALUE;
        return result;
    }
    void reset(HANDLE value = INVALID_HANDLE_VALUE) noexcept {
        if (valid()) {
            static_cast<void>(CloseHandle(value_));
        }
        value_ = value;
    }

private:
    HANDLE value_;
};
#else
class ScopedFd {
public:
    explicit ScopedFd(int value = -1) : value_(value) {}
    ~ScopedFd() { reset(); }
    ScopedFd(const ScopedFd&) = delete;
    ScopedFd& operator=(const ScopedFd&) = delete;

    int get() const noexcept { return value_; }
    bool valid() const noexcept { return value_ >= 0; }
    int release() noexcept {
        const int result = value_;
        value_ = -1;
        return result;
    }
    void reset(int value = -1) noexcept {
        if (valid()) {
            static_cast<void>(::close(value_));
        }
        value_ = value;
    }

private:
    int value_;
};
#endif

fs::path temporary_name(const fs::path& target) {
    static std::atomic<std::uint64_t> serial{0};
    std::random_device random;
    const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    const std::uint64_t noise = (static_cast<std::uint64_t>(random()) << 32U) ^
                                static_cast<std::uint64_t>(random()) ^
                                static_cast<std::uint64_t>(ticks) ^ serial.fetch_add(1);
    auto result = target;
    result += ".tmp-" + std::to_string(noise);
    return result;
}

fs::path write_temporary_exclusive(const fs::path& target, const std::string_view contents) {
    for (unsigned attempt = 0; attempt < 128U; ++attempt) {
        const auto temporary = temporary_name(target);
        bool created = false;
        try {
#ifdef _WIN32
            ScopedHandle output(CreateFileW(temporary.wstring().c_str(), GENERIC_WRITE, 0, nullptr,
                                            CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
            if (!output.valid()) {
                const DWORD error = GetLastError();
                if (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS) {
                    continue;
                }
                throw std::runtime_error("Cannot create temporary persistence file " + temporary.string() +
                                         ": " + std::system_category().message(static_cast<int>(error)));
            }
            created = true;
            std::size_t offset = 0;
            while (offset < contents.size()) {
                const auto chunk = static_cast<DWORD>(
                    std::min<std::size_t>(contents.size() - offset, 1024U * 1024U));
                DWORD written = 0;
                if (WriteFile(output.get(), contents.data() + offset, chunk, &written, nullptr) == 0 ||
                    written == 0) {
                    const DWORD error = GetLastError();
                    throw std::runtime_error("Cannot write temporary persistence file " + temporary.string() +
                                             ": " + std::system_category().message(static_cast<int>(error)));
                }
                offset += written;
            }
            if (FlushFileBuffers(output.get()) == 0) {
                const DWORD error = GetLastError();
                throw std::runtime_error("Cannot flush temporary persistence file " + temporary.string() +
                                         ": " + std::system_category().message(static_cast<int>(error)));
            }
            const HANDLE raw = output.release();
            if (CloseHandle(raw) == 0) {
                const DWORD error = GetLastError();
                throw std::runtime_error("Cannot close temporary persistence file " + temporary.string() +
                                         ": " + std::system_category().message(static_cast<int>(error)));
            }
#else
            int descriptor = -1;
            do {
                descriptor = ::open(temporary.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                                    0600);
            } while (descriptor < 0 && errno == EINTR);
            ScopedFd output(descriptor);
            if (!output.valid()) {
                const int error = errno;
                if (error == EEXIST || error == ELOOP) {
                    continue;
                }
                throw std::runtime_error("Cannot create temporary persistence file " + temporary.string() +
                                         ": " + std::generic_category().message(error));
            }
            created = true;
            std::size_t offset = 0;
            while (offset < contents.size()) {
                const auto chunk = std::min<std::size_t>(contents.size() - offset, 1024U * 1024U);
                const ssize_t written = ::write(output.get(), contents.data() + offset, chunk);
                if (written < 0 && errno == EINTR) {
                    continue;
                }
                if (written <= 0) {
                    const int error = errno;
                    throw std::runtime_error("Cannot write temporary persistence file " + temporary.string() +
                                             ": " + std::generic_category().message(error));
                }
                offset += static_cast<std::size_t>(written);
            }
            int synced = 0;
            do {
                synced = ::fsync(output.get());
            } while (synced != 0 && errno == EINTR);
            if (synced != 0) {
                const int error = errno;
                throw std::runtime_error("Cannot flush temporary persistence file " + temporary.string() +
                                         ": " + std::generic_category().message(error));
            }
            const int raw = output.release();
            if (::close(raw) != 0) {
                const int error = errno;
                throw std::runtime_error("Cannot close temporary persistence file " + temporary.string() +
                                         ": " + std::generic_category().message(error));
            }
#endif
        } catch (...) {
            if (created) {
                std::error_code ignored;
                fs::remove(temporary, ignored);
            }
            throw;
        }
        return temporary;
    }
    throw std::runtime_error("Cannot allocate a unique temporary persistence file for " + target.string());
}

enum class NoReplaceResult { renamed, already_exists };

NoReplaceResult rename_noreplace(const fs::path& source, const fs::path& target) {
#ifdef _WIN32
    if (MoveFileExW(source.wstring().c_str(), target.wstring().c_str(), MOVEFILE_WRITE_THROUGH) != 0) {
        return NoReplaceResult::renamed;
    }
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS ||
        (error == ERROR_ACCESS_DENIED && path_exists_including_symlink(target))) {
        return NoReplaceResult::already_exists;
    }
    throw std::runtime_error("Cannot quarantine persistence file " + source.string() + ": " +
                             std::system_category().message(static_cast<int>(error)));
#else
#ifdef SYS_renameat2
    // Linux RENAME_NOREPLACE: fail rather than falling back to link()+unlink(),
    // which could unlink a newer generation published between the two calls.
    const long result = ::syscall(SYS_renameat2, AT_FDCWD, source.c_str(), AT_FDCWD, target.c_str(), 1);
    if (result == 0) {
        return NoReplaceResult::renamed;
    }
    const int error = errno;
    if (error == EEXIST) {
        return NoReplaceResult::already_exists;
    }
    throw std::runtime_error("Cannot quarantine persistence file without replacement " + source.string() +
                             ": " + std::generic_category().message(error));
#else
    throw std::runtime_error("No-replace persistence quarantine is unsupported on this platform: " +
                             source.string());
#endif
#endif
}

class PersistenceLock {
public:
    explicit PersistenceLock(const fs::path& path) {
        reject_symlink(path);
#ifdef _WIN32
        handle_.reset(CreateFileW(path.wstring().c_str(), GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (!handle_.valid()) {
            const DWORD error = GetLastError();
            throw std::runtime_error("Cannot open persistence lock " + path.string() + ": " +
                                     std::system_category().message(static_cast<int>(error)));
        }
        if (LockFileEx(handle_.get(), LOCKFILE_EXCLUSIVE_LOCK, 0, MAXDWORD, MAXDWORD, &overlapped_) == 0) {
            const DWORD error = GetLastError();
            throw std::runtime_error("Cannot lock persistence file " + path.string() + ": " +
                                     std::system_category().message(static_cast<int>(error)));
        }
#else
        int descriptor = -1;
        do {
            descriptor = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
        } while (descriptor < 0 && errno == EINTR);
        descriptor_.reset(descriptor);
        if (!descriptor_.valid()) {
            const int error = errno;
            throw std::runtime_error("Cannot open persistence lock " + path.string() + ": " +
                                     std::generic_category().message(error));
        }
        int locked = 0;
        do {
            locked = ::flock(descriptor_.get(), LOCK_EX);
        } while (locked != 0 && errno == EINTR);
        if (locked != 0) {
            const int error = errno;
            throw std::runtime_error("Cannot lock persistence file " + path.string() + ": " +
                                     std::generic_category().message(error));
        }
#endif
        locked_ = true;
    }

    ~PersistenceLock() {
        if (!locked_) {
            return;
        }
#ifdef _WIN32
        static_cast<void>(UnlockFileEx(handle_.get(), 0, MAXDWORD, MAXDWORD, &overlapped_));
#else
        static_cast<void>(::flock(descriptor_.get(), LOCK_UN));
#endif
    }

    PersistenceLock(const PersistenceLock&) = delete;
    PersistenceLock& operator=(const PersistenceLock&) = delete;

private:
#ifdef _WIN32
    ScopedHandle handle_;
    OVERLAPPED overlapped_{};
#else
    ScopedFd descriptor_;
#endif
    bool locked_ = false;
};

void replace_atomic(const fs::path& temporary, const fs::path& target) {
#ifdef _WIN32
    if (MoveFileExW(temporary.wstring().c_str(), target.wstring().c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
        throw std::runtime_error("Cannot atomically replace persistence file: " + target.string());
    }
#else
    if (std::rename(temporary.string().c_str(), target.string().c_str()) != 0) {
        throw std::runtime_error("Cannot atomically replace persistence file: " + target.string());
    }
#endif
}

} // namespace

std::string normalize_initials(const std::string_view value) {
    if (value.size() != 3U) {
        throw std::invalid_argument("Initials must contain exactly three letters");
    }
    std::string result;
    result.reserve(3U);
    for (const unsigned char character : value) {
        if (character >= 'a' && character <= 'z') {
            result.push_back(static_cast<char>(character - 'a' + 'A'));
        } else if (character >= 'A' && character <= 'Z') {
            result.push_back(static_cast<char>(character));
        } else {
            throw std::invalid_argument("Initials must contain only ASCII A-Z letters");
        }
    }
    return result;
}

bool valid_initials(const std::string_view value) noexcept {
    if (value.size() != 3U) {
        return false;
    }
    for (const unsigned char character : value) {
        if (character < 'A' || character > 'Z') {
            return false;
        }
    }
    return true;
}

void validate_settings(const Settings& settings) {
    if (settings.scale < 1U || settings.scale > 4U) {
        throw std::invalid_argument("Settings scale must be in 1..4");
    }
    if (settings.master_volume > 100U || settings.music_volume > 100U || settings.sfx_volume > 100U) {
        throw std::invalid_argument("Settings volumes must be in 0..100");
    }
    if (settings.interpolation != InterpolationSetting::nearest &&
        settings.interpolation != InterpolationSetting::linear) {
        throw std::invalid_argument("Settings interpolation is invalid");
    }
    check_table(settings.last_table);
    if (settings.last_mode != "viewer" && settings.last_mode != "play" && settings.last_mode != "game") {
        throw std::invalid_argument("Settings last_mode must be viewer, play or game");
    }
    if (settings.last_mode == "play" && settings.last_table != 1 && settings.last_table != 2 &&
        settings.last_table != 13) {
        throw std::invalid_argument("Settings play mode is available only for EP1/EP2/EP13");
    }
}

void validate_high_score_entry(const HighScoreEntry& entry) {
    if (!valid_initials(entry.initials)) {
        throw std::invalid_argument("Stored high-score initials must be three uppercase A-Z letters");
    }
    if (entry.timestamp > maximum_persistence_timestamp) {
        throw std::invalid_argument("High-score timestamp is outside the supported Unix-time range");
    }
}

const std::vector<HighScoreEntry>& HighScoreBook::entries(const int table) const {
    check_table(table);
    return tables_[static_cast<std::size_t>(table)];
}

std::optional<std::size_t> HighScoreBook::rank(const int table, const std::uint32_t score) const {
    const auto& list = entries(table);
    if (score == 0U) {
        return std::nullopt;
    }
    std::size_t index = 0;
    while (index < list.size() && score <= list[index].score) {
        ++index;
    }
    if (index >= high_score_capacity) {
        return std::nullopt;
    }
    return index;
}

std::optional<std::size_t> HighScoreBook::insert(const int table, HighScoreEntry entry) {
    check_table(table);
    entry.initials = normalize_initials(entry.initials);
    validate_high_score_entry(entry);
    const auto position = rank(table, entry.score);
    if (!position) {
        return std::nullopt;
    }
    auto& list = tables_[static_cast<std::size_t>(table)];
    list.insert(list.begin() + static_cast<std::ptrdiff_t>(*position), std::move(entry));
    if (list.size() > high_score_capacity) {
        list.resize(high_score_capacity);
    }
    return position;
}

void HighScoreBook::set_entries(const int table, std::vector<HighScoreEntry> entries) {
    check_table(table);
    if (entries.size() > high_score_capacity) {
        throw std::invalid_argument("A high-score table cannot contain more than ten entries");
    }
    for (std::size_t index = 0; index < entries.size(); ++index) {
        validate_high_score_entry(entries[index]);
        if (index != 0 && entries[index - 1U].score < entries[index].score) {
            throw std::invalid_argument("Stored high scores are not sorted descending");
        }
    }
    tables_[static_cast<std::size_t>(table)] = std::move(entries);
}

void HighScoreBook::clear(const int table) {
    check_table(table);
    tables_[static_cast<std::size_t>(table)].clear();
}

std::string settings_to_json(const Settings& settings) {
    validate_settings(settings);
    std::string output = "{\n";
    output += "  \"version\": " + std::to_string(persistence_version) + ",\n";
    output += "  \"fullscreen\": " + std::string(settings.fullscreen ? "true" : "false") + ",\n";
    output += "  \"scale\": " + std::to_string(settings.scale) + ",\n";
    output += "  \"music\": " + std::string(settings.music_enabled ? "true" : "false") + ",\n";
    output += "  \"sfx\": " + std::string(settings.sfx_enabled ? "true" : "false") + ",\n";
    output += "  \"master_volume\": " + std::to_string(settings.master_volume) + ",\n";
    output += "  \"music_volume\": " + std::to_string(settings.music_volume) + ",\n";
    output += "  \"sfx_volume\": " + std::to_string(settings.sfx_volume) + ",\n";
    output += "  \"interpolation\": " +
              json_quote(settings.interpolation == InterpolationSetting::linear ? "linear" : "nearest") + ",\n";
    output += "  \"presentation\": " + std::string(settings.presentation_enabled ? "true" : "false") + ",\n";
    output += "  \"last_table\": " + std::to_string(settings.last_table) + ",\n";
    output += "  \"last_mode\": " + json_quote(settings.last_mode) + "\n";
    output += "}\n";
    return output;
}

Settings settings_from_json(const std::string_view json) {
    const auto root = parse_json(json, maximum_settings_bytes);
    expect_type(root, JsonType::object, "a settings object");
    const std::set<std::string_view> allowed{
        "version", "fullscreen", "scale", "music", "music_enabled", "sfx", "sfx_enabled",
        "master_volume", "music_volume", "sfx_volume", "interpolation", "presentation",
        "presentation_enabled", "last_table", "last_mode"};
    expect_members(root, allowed);

    std::optional<std::uint64_t> version;
    std::optional<bool> fullscreen;
    std::optional<std::uint64_t> scale;
    std::optional<bool> music;
    std::optional<bool> sfx;
    std::optional<std::uint64_t> master_volume;
    std::optional<std::uint64_t> music_volume;
    std::optional<std::uint64_t> sfx_volume;
    std::optional<InterpolationSetting> interpolation;
    std::optional<bool> presentation;
    std::optional<std::uint64_t> last_table;
    std::optional<std::string> last_mode;

    const auto once = [](auto& slot) {
        if (slot.has_value()) {
            throw std::invalid_argument("Duplicate aliased persistence setting");
        }
    };
    for (const auto& [key, value] : root.members) {
        if (key == "version") {
            once(version); version = unsigned_integer(value, key);
        } else if (key == "fullscreen") {
            once(fullscreen); fullscreen = boolean(value, key);
        } else if (key == "scale") {
            once(scale); scale = unsigned_integer(value, key);
        } else if (key == "music" || key == "music_enabled") {
            once(music); music = boolean(value, key);
        } else if (key == "sfx" || key == "sfx_enabled") {
            once(sfx); sfx = boolean(value, key);
        } else if (key == "master_volume") {
            once(master_volume); master_volume = unsigned_integer(value, key);
        } else if (key == "music_volume") {
            once(music_volume); music_volume = unsigned_integer(value, key);
        } else if (key == "sfx_volume") {
            once(sfx_volume); sfx_volume = unsigned_integer(value, key);
        } else if (key == "interpolation") {
            once(interpolation);
            if (value.type == JsonType::boolean) {
                interpolation = value.boolean ? InterpolationSetting::linear : InterpolationSetting::nearest;
            } else {
                const auto& text = string_value(value, key);
                if (text == "nearest") interpolation = InterpolationSetting::nearest;
                else if (text == "linear") interpolation = InterpolationSetting::linear;
                else throw std::invalid_argument("Unknown interpolation setting");
            }
        } else if (key == "presentation" || key == "presentation_enabled") {
            once(presentation); presentation = boolean(value, key);
        } else if (key == "last_table") {
            once(last_table); last_table = unsigned_integer(value, key);
        } else if (key == "last_mode") {
            once(last_mode); last_mode = string_value(value, key);
        }
    }

    if (!version || *version != persistence_version || !fullscreen || !scale || !music || !sfx ||
        !master_volume || !music_volume || !sfx_volume || !interpolation || !presentation ||
        !last_table || !last_mode) {
        throw std::invalid_argument("Settings JSON is incomplete or has an unsupported version");
    }
    if (*scale > std::numeric_limits<unsigned>::max() || *master_volume > std::numeric_limits<unsigned>::max() ||
        *music_volume > std::numeric_limits<unsigned>::max() || *sfx_volume > std::numeric_limits<unsigned>::max() ||
        *last_table > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("Settings integer is outside its supported range");
    }
    Settings result;
    result.fullscreen = *fullscreen;
    result.scale = static_cast<unsigned>(*scale);
    result.music_enabled = *music;
    result.sfx_enabled = *sfx;
    result.master_volume = static_cast<unsigned>(*master_volume);
    result.music_volume = static_cast<unsigned>(*music_volume);
    result.sfx_volume = static_cast<unsigned>(*sfx_volume);
    result.interpolation = *interpolation;
    result.presentation_enabled = *presentation;
    result.last_table = static_cast<int>(*last_table);
    result.last_mode = *last_mode;
    validate_settings(result);
    return result;
}

std::string highscores_to_json(const HighScoreBook& book) {
    std::string output = "{\n  \"version\": " + std::to_string(persistence_version) + ",\n  \"tables\": {";
    bool first_table = true;
    for (int table = 1; table <= persistence_table_count; ++table) {
        const auto& list = book.entries(table);
        if (list.empty()) {
            continue;
        }
        if (list.size() > high_score_capacity) {
            throw std::invalid_argument("High-score table exceeds ten entries");
        }
        if (!first_table) {
            output += ',';
        }
        first_table = false;
        output += "\n    " + json_quote(std::to_string(table)) + ": [\n";
        for (std::size_t index = 0; index < list.size(); ++index) {
            const auto& entry = list[index];
            validate_high_score_entry(entry);
            if (index != 0 && list[index - 1U].score < entry.score) {
                throw std::invalid_argument("High scores are not sorted descending");
            }
            output += "      {\"initials\": " + json_quote(entry.initials) +
                      ", \"score\": " + std::to_string(entry.score) +
                      ", \"timestamp\": " + std::to_string(entry.timestamp) + "}";
            if (index + 1U != list.size()) {
                output += ',';
            }
            output += '\n';
        }
        output += "    ]";
    }
    if (!first_table) {
        output += '\n';
        output += "  ";
    }
    output += "}\n}\n";
    return output;
}

HighScoreBook highscores_from_json(const std::string_view json) {
    const auto root = parse_json(json, maximum_highscores_bytes);
    expect_members(root, {"version", "tables"});
    if (unsigned_integer(required(root, "version"), "version") != persistence_version) {
        throw std::invalid_argument("Unsupported highscores.json version");
    }
    const auto& tables = required(root, "tables");
    expect_type(tables, JsonType::object, "a tables object");
    HighScoreBook result;
    for (const auto& [key, value] : tables.members) {
        if (key.empty() || key.size() > 2U || (key.size() == 2U && key[0] == '0')) {
            throw std::invalid_argument("Invalid high-score table key");
        }
        int table = 0;
        const auto parsed = std::from_chars(key.data(), key.data() + key.size(), table);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size()) {
            throw std::invalid_argument("Invalid high-score table key");
        }
        check_table(table);
        expect_type(value, JsonType::array, "a high-score array");
        if (value.elements.size() > high_score_capacity) {
            throw std::invalid_argument("High-score array exceeds ten entries");
        }
        std::vector<HighScoreEntry> entries;
        entries.reserve(value.elements.size());
        for (const auto& item : value.elements) {
            expect_members(item, {"initials", "score", "timestamp"});
            const auto& initials = string_value(required(item, "initials"), "initials");
            if (!valid_initials(initials)) {
                throw std::invalid_argument("Stored initials are not three uppercase letters");
            }
            const auto score = unsigned_integer(required(item, "score"), "score");
            const auto timestamp = unsigned_integer(required(item, "timestamp"), "timestamp");
            if (score > std::numeric_limits<std::uint32_t>::max() ||
                timestamp > maximum_persistence_timestamp) {
                throw std::invalid_argument("High-score numeric field is out of range");
            }
            entries.push_back(HighScoreEntry{initials, static_cast<std::uint32_t>(score), timestamp});
        }
        result.set_entries(table, std::move(entries));
    }
    return result;
}

fs::path default_save_directory() {
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata != nullptr && *appdata != '\0') {
        return fs::path(appdata) / "epic-pinball";
    }
    if (const char* profile = std::getenv("USERPROFILE"); profile != nullptr && *profile != '\0') {
        return fs::path(profile) / "AppData" / "Roaming" / "epic-pinball";
    }
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg != nullptr && *xdg != '\0') {
        return fs::path(xdg) / "epic-pinball";
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return fs::path(home) / ".local" / "share" / "epic-pinball";
    }
#endif
    throw std::runtime_error("Cannot determine the per-user epic-pinball save directory; use --saves DIR");
}

fs::path resolve_save_directory(const fs::path& explicit_directory) {
    return normalized_absolute(explicit_directory.empty() ? default_save_directory() : explicit_directory);
}

bool persistence_path_within(const fs::path& directory, const fs::path& path) {
    const auto parent = normalized_absolute(directory);
    const auto child = normalized_absolute(path);
    auto parent_part = parent.begin();
    auto child_part = child.begin();
    for (; parent_part != parent.end(); ++parent_part, ++child_part) {
        if (child_part == child.end() || !component_equal(*parent_part, *child_part)) {
            return false;
        }
    }
    return true;
}

void ensure_persistence_outside_data(const fs::path& save_directory, const fs::path& data_directory) {
    if (data_directory.empty()) {
        return;
    }
    if (save_directory.empty()) {
        throw std::invalid_argument("Persistence directory cannot be empty");
    }
    if (persistence_path_within(data_directory, save_directory)) {
        throw std::invalid_argument("Persistence files must be outside the --data directory");
    }
}

void atomic_write_text(const fs::path& target, const std::string_view contents,
                       const std::uint64_t maximum_bytes, const fs::path& data_directory) {
    if (target.empty() || maximum_bytes == 0U || contents.size() > maximum_bytes) {
        throw std::invalid_argument("Atomic persistence write exceeds its bounds");
    }
    const auto lexical_target = absolute_normal(target);
    if (!lexical_target.has_filename()) {
        throw std::invalid_argument("Persistence target must name a file");
    }
    // Inspect the original final component before canonicalization resolves it.
    reject_symlink(lexical_target);
    const auto absolute_target = normalized_absolute(lexical_target.parent_path()) / lexical_target.filename();
    ensure_persistence_outside_data(absolute_target.parent_path(), data_directory);
    ensure_persistence_outside_data(absolute_target, data_directory);
    std::error_code error;
    fs::create_directories(absolute_target.parent_path(), error);
    if (error) {
        throw std::runtime_error("Cannot create persistence directory: " + error.message());
    }
    reject_symlink(absolute_target);
    const auto target_status = path_status(absolute_target);
    const bool target_exists = target_status.type() != fs::file_type::not_found &&
                               target_status.type() != fs::file_type::none;
    if (target_exists && !fs::is_regular_file(target_status)) {
        throw std::invalid_argument("Persistence target is not a regular file: " + absolute_target.string());
    }

    const auto temporary = write_temporary_exclusive(absolute_target, contents);
    bool keep_temporary = false;
    struct Cleanup {
        fs::path path;
        bool& keep;
        ~Cleanup() {
            if (!keep) {
                std::error_code ignored;
                fs::remove(path, ignored);
            }
        }
    } cleanup{temporary, keep_temporary};

    replace_atomic(temporary, absolute_target);
    keep_temporary = true; // The temporary pathname no longer exists after rename.
}

Persistence::Persistence(fs::path save_directory, fs::path data_directory)
    : directory_(resolve_save_directory(save_directory)),
      data_directory_(data_directory.empty() ? fs::path{} : normalized_absolute(data_directory)),
      settings_path_(directory_ / "settings.json"), highscores_path_(directory_ / "highscores.json") {
    load_settings();
    load_highscores();
}

void Persistence::ensure_directory() const {
    ensure_persistence_outside_data(directory_, data_directory_);
    std::error_code error;
    fs::create_directories(directory_, error);
    if (error) {
        throw std::runtime_error("Cannot create persistence directory: " + error.message());
    }
}

fs::path Persistence::quarantine(const fs::path& path) {
    // The caller holds the per-file lock across read/diagnostic/quarantine.
    // The no-replace primitive also protects the destination from collisions.
    for (unsigned index = 0; index < 1000U; ++index) {
        fs::path candidate = path;
        candidate += index == 0U ? ".bad" : ".bad." + std::to_string(index);
        if (rename_noreplace(path, candidate) == NoReplaceResult::renamed) {
            quarantined_files_.push_back(candidate);
            return candidate;
        }
    }
    throw std::runtime_error("Too many persistence quarantine files; refusing to overwrite one");
}

std::optional<std::string> Persistence::read_persistence_file(const fs::path& path,
                                                               const std::uint64_t maximum_bytes) {
    const auto status = path_status(path);
    if (status.type() == fs::file_type::not_found || status.type() == fs::file_type::none) {
        return std::nullopt;
    }
    if (fs::is_symlink(status)) {
        throw std::invalid_argument("Persistence input cannot be a symbolic link: " + path.string());
    }
    if (!fs::is_regular_file(status)) {
        throw std::runtime_error("Persistence input is not a regular file: " + path.string());
    }
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error) {
        throw std::runtime_error("Cannot determine persistence input size " + path.string() + ": " +
                                 error.message());
    }
    if (size > maximum_bytes) {
        static_cast<void>(quarantine(path));
        return std::nullopt;
    }
    // FormatError from open/read/size changes is deliberately not converted into
    // corruption quarantine. Only the JSON parser's invalid_argument is caught
    // by read_settings/read_highscores.
    return read_bounded(path, maximum_bytes);
}

Settings Persistence::read_settings() {
    const auto contents = read_persistence_file(settings_path_, maximum_settings_bytes);
    if (!contents) {
        return Settings{};
    }
    try {
        return settings_from_json(*contents);
    } catch (const std::invalid_argument&) {
        static_cast<void>(quarantine(settings_path_));
        return Settings{};
    }
}

void Persistence::load_settings() {
    ensure_directory();
    auto lock_path = settings_path_;
    lock_path += ".lock";
    PersistenceLock lock(lock_path);
    settings_ = read_settings();
}

HighScoreBook Persistence::read_highscores() {
    const auto contents = read_persistence_file(highscores_path_, maximum_highscores_bytes);
    if (!contents) {
        return HighScoreBook{};
    }
    try {
        return highscores_from_json(*contents);
    } catch (const std::invalid_argument&) {
        static_cast<void>(quarantine(highscores_path_));
        return HighScoreBook{};
    }
}

void Persistence::load_highscores() {
    ensure_directory();
    auto lock_path = highscores_path_;
    lock_path += ".lock";
    PersistenceLock lock(lock_path);
    highscores_ = read_highscores();
}

void Persistence::save_settings() {
    validate_settings(settings_);
    ensure_directory();
    auto lock_path = settings_path_;
    lock_path += ".lock";
    PersistenceLock lock(lock_path);
    atomic_write_text(settings_path_, settings_to_json(settings_), maximum_settings_bytes, data_directory_);
}

std::optional<std::size_t> Persistence::add_high_score(const int table, HighScoreEntry entry) {
    ensure_directory();
    auto lock_path = highscores_path_;
    lock_path += ".lock";
    PersistenceLock lock(lock_path);
    // Refresh a local copy inside the interprocess lock. Neither a rejected
    // insertion nor a failed write changes this instance's in-memory book.
    auto updated = read_highscores();
    const auto position = updated.insert(table, std::move(entry));
    if (!position) {
        return std::nullopt;
    }
    atomic_write_text(highscores_path_, highscores_to_json(updated), maximum_highscores_bytes,
                      data_directory_);
    highscores_ = std::move(updated);
    return position;
}

} // namespace epic::core
