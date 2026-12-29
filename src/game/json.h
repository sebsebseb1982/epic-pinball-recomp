// Small bounded JSON reader for scenarios and local validation oracles.
// Numbers retain their token; integer consumers never pass through double.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace epic::game::json {

enum class Type { null, boolean, number, string, array, object };

struct Limits {
    std::size_t maximum_bytes = 1024U * 1024U;
    std::size_t maximum_depth = 24;
    std::size_t maximum_nodes = 200000;
    std::size_t maximum_string_bytes = 4096;
    std::size_t maximum_container_elements = 100000;
};

class Value {
public:
    Type type = Type::null;
    bool boolean = false;
    std::string text; // String contents, or the exact JSON number token.
    std::vector<Value> elements;
    std::vector<std::pair<std::string, Value>> members;

    const Value* find(std::string_view key) const noexcept;
    bool is(Type expected) const noexcept { return type == expected; }
    std::int64_t integer() const;
    const std::string& string() const;
    bool boolean_value() const;
    const std::vector<Value>& array() const;
    const std::vector<std::pair<std::string, Value>>& object() const;
};

Value parse(std::string_view input, const Limits& limits = {});
Value parse_file(const std::filesystem::path& path, const Limits& limits = {});

} // namespace epic::game::json
