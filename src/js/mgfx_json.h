#pragma once

#include <format>
#include <string>
#include <string_view>

namespace mgfx::js_detail {

inline std::string jsonString(std::string_view s)
{
    std::string out = "\"";
    for (unsigned char ch : s) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) out += std::format("\\u{:04x}", static_cast<int>(ch));
                else out += static_cast<char>(ch);
        }
    }
    return out + "\"";
}

} // namespace mgfx::js_detail
