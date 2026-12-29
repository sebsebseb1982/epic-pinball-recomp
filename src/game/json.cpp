#include "game/json.h"

#include "core/binary_reader.h"

#include <charconv>
#include <stdexcept>
#include <string>
#include <system_error>

namespace epic::game::json {
namespace {

class Parser {
public:
    Parser(const std::string_view input, const Limits& limits) : input_(input), limits_(limits) {
        if (input.size() > limits.maximum_bytes) {
            fail("input exceeds the configured byte limit");
        }
    }

    Value run() {
        skip_space();
        Value result = value(0);
        skip_space();
        if (position_ != input_.size()) {
            fail("trailing characters after the JSON value");
        }
        return result;
    }

private:
    [[noreturn]] void fail(const std::string& message) const {
        throw std::invalid_argument("JSON byte " + std::to_string(position_) + ": " + message);
    }

    void skip_space() noexcept {
        while (position_ < input_.size()) {
            const char value = input_[position_];
            if (value != ' ' && value != '\t' && value != '\n' && value != '\r') {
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

    void literal(const std::string_view text) {
        if (input_.substr(position_, text.size()) != text) {
            fail("invalid JSON literal");
        }
        position_ += text.size();
    }

    void node() {
        ++nodes_;
        if (nodes_ > limits_.maximum_nodes) {
            fail("JSON node limit exceeded");
        }
    }

    Value value(const std::size_t depth) {
        if (depth > limits_.maximum_depth) {
            fail("JSON nesting limit exceeded");
        }
        node();
        if (position_ >= input_.size()) {
            fail("expected a JSON value");
        }
        switch (input_[position_]) {
            case 'n': {
                literal("null");
                return Value{};
            }
            case 't': {
                literal("true");
                Value result;
                result.type = Type::boolean;
                result.boolean = true;
                return result;
            }
            case 'f': {
                literal("false");
                Value result;
                result.type = Type::boolean;
                return result;
            }
            case '"': {
                Value result;
                result.type = Type::string;
                result.text = string();
                return result;
            }
            case '[':
                return array(depth);
            case '{':
                return object(depth);
            default:
                return number();
        }
    }

    static int hex(const char value) noexcept {
        if (value >= '0' && value <= '9') {
            return value - '0';
        }
        if (value >= 'a' && value <= 'f') {
            return value - 'a' + 10;
        }
        if (value >= 'A' && value <= 'F') {
            return value - 'A' + 10;
        }
        return -1;
    }

    std::uint16_t unicode_unit() {
        if (position_ + 4U > input_.size()) {
            fail("truncated Unicode escape");
        }
        std::uint16_t value = 0;
        for (unsigned index = 0; index < 4; ++index) {
            const int digit = hex(input_[position_++]);
            if (digit < 0) {
                fail("invalid Unicode escape");
            }
            value = static_cast<std::uint16_t>(value * 16U + static_cast<unsigned>(digit));
        }
        return value;
    }

    void append_utf8(std::string& output, std::uint32_t codepoint) {
        if (codepoint <= 0x7f) {
            output.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7ff) {
            output.push_back(static_cast<char>(0xc0U | (codepoint >> 6U)));
            output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
        } else if (codepoint <= 0xffff) {
            output.push_back(static_cast<char>(0xe0U | (codepoint >> 12U)));
            output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
            output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
        } else {
            output.push_back(static_cast<char>(0xf0U | (codepoint >> 18U)));
            output.push_back(static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3fU)));
            output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
            output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
        }
        if (output.size() > limits_.maximum_string_bytes) {
            fail("JSON string byte limit exceeded");
        }
    }

    std::string string() {
        if (!consume('"')) {
            fail("expected a string");
        }
        std::string output;
        while (position_ < input_.size()) {
            const unsigned char value = static_cast<unsigned char>(input_[position_++]);
            if (value == '"') {
                return output;
            }
            if (value < 0x20) {
                fail("unescaped control byte in string");
            }
            if (value != '\\') {
                output.push_back(static_cast<char>(value));
            } else {
                if (position_ >= input_.size()) {
                    fail("truncated string escape");
                }
                const char escape = input_[position_++];
                switch (escape) {
                    case '"': output.push_back('"'); break;
                    case '\\': output.push_back('\\'); break;
                    case '/': output.push_back('/'); break;
                    case 'b': output.push_back('\b'); break;
                    case 'f': output.push_back('\f'); break;
                    case 'n': output.push_back('\n'); break;
                    case 'r': output.push_back('\r'); break;
                    case 't': output.push_back('\t'); break;
                    case 'u': {
                        std::uint32_t codepoint = unicode_unit();
                        if (codepoint >= 0xd800 && codepoint <= 0xdbff) {
                            if (position_ + 2U > input_.size() || input_[position_] != '\\' ||
                                input_[position_ + 1U] != 'u') {
                                fail("high surrogate without a low surrogate");
                            }
                            position_ += 2;
                            const std::uint32_t low = unicode_unit();
                            if (low < 0xdc00 || low > 0xdfff) {
                                fail("invalid low surrogate");
                            }
                            codepoint = 0x10000U + ((codepoint - 0xd800U) << 10U) + (low - 0xdc00U);
                        } else if (codepoint >= 0xdc00 && codepoint <= 0xdfff) {
                            fail("low surrogate without a high surrogate");
                        }
                        append_utf8(output, codepoint);
                        break;
                    }
                    default:
                        fail("unknown string escape");
                }
            }
            if (output.size() > limits_.maximum_string_bytes) {
                fail("JSON string byte limit exceeded");
            }
        }
        fail("unterminated string");
    }

    Value number() {
        const std::size_t start = position_;
        consume('-');
        if (position_ >= input_.size()) {
            fail("truncated number");
        }
        if (consume('0')) {
            if (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                fail("leading zero in number");
            }
        } else {
            if (input_[position_] < '1' || input_[position_] > '9') {
                fail("expected a JSON value or number");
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
        Value result;
        result.type = Type::number;
        result.text = std::string(input_.substr(start, position_ - start));
        return result;
    }

    Value array(const std::size_t depth) {
        consume('[');
        Value result;
        result.type = Type::array;
        skip_space();
        if (consume(']')) {
            return result;
        }
        while (true) {
            if (result.elements.size() >= limits_.maximum_container_elements) {
                fail("JSON array element limit exceeded");
            }
            skip_space();
            result.elements.push_back(value(depth + 1U));
            skip_space();
            if (consume(']')) {
                return result;
            }
            if (!consume(',')) {
                fail("expected ',' or ']' in array");
            }
        }
    }

    Value object(const std::size_t depth) {
        consume('{');
        Value result;
        result.type = Type::object;
        skip_space();
        if (consume('}')) {
            return result;
        }
        while (true) {
            if (result.members.size() >= limits_.maximum_container_elements) {
                fail("JSON object member limit exceeded");
            }
            skip_space();
            std::string key = string();
            if (result.find(key) != nullptr) {
                fail("duplicate object key: " + key);
            }
            skip_space();
            if (!consume(':')) {
                fail("expected ':' after object key");
            }
            skip_space();
            result.members.emplace_back(std::move(key), value(depth + 1U));
            skip_space();
            if (consume('}')) {
                return result;
            }
            if (!consume(',')) {
                fail("expected ',' or '}' in object");
            }
        }
    }

    std::string_view input_;
    Limits limits_;
    std::size_t position_ = 0;
    std::size_t nodes_ = 0;
};

void expect_type(const Value& value, const Type type, const char* description) {
    if (value.type != type) {
        throw std::invalid_argument(std::string("JSON value is not ") + description);
    }
}

} // namespace

const Value* Value::find(const std::string_view key) const noexcept {
    if (type != Type::object) {
        return nullptr;
    }
    for (const auto& [member_key, value] : members) {
        if (member_key == key) {
            return &value;
        }
    }
    return nullptr;
}

std::int64_t Value::integer() const {
    expect_type(*this, Type::number, "an integer number");
    std::int64_t result = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
        throw std::invalid_argument("JSON number is not a signed 64-bit integer: " + text);
    }
    return result;
}

const std::string& Value::string() const {
    expect_type(*this, Type::string, "a string");
    return text;
}

bool Value::boolean_value() const {
    expect_type(*this, Type::boolean, "a boolean");
    return boolean;
}

const std::vector<Value>& Value::array() const {
    expect_type(*this, Type::array, "an array");
    return elements;
}

const std::vector<std::pair<std::string, Value>>& Value::object() const {
    expect_type(*this, Type::object, "an object");
    return members;
}

Value parse(const std::string_view input, const Limits& limits) {
    return Parser(input, limits).run();
}

Value parse_file(const std::filesystem::path& path, const Limits& limits) {
    const auto bytes = core::read_file_bytes(path, limits.maximum_bytes);
    if (bytes.empty()) {
        return parse(std::string_view{}, limits);
    }
    return parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), limits);
}

} // namespace epic::game::json
