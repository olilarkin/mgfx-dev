#include "mgfx_gaussian_splat_internal.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <locale>
#include <sstream>
#include <string_view>

namespace mgfx {
namespace {

float readFloat(const uint8_t* p) {
    return std::bit_cast<float>(uint32_t(p[0]) | uint32_t(p[1]) << 8 |
                                uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24);
}

bool decodeSplat(std::span<const uint8_t> bytes, std::vector<GaussianSplat>& out,
                 std::string& error) {
    if (bytes.empty() || bytes.size() % 32) {
        error = "Expected complete 32-byte .splat records";
        return false;
    }
    out.resize(bytes.size() / 32);
    for (auto& s : out) {
        const auto* row = bytes.data();
        for (int i = 0; i < 3; ++i) {
            s.center[i] = readFloat(row + 4 * i);
            s.scale[i] = readFloat(row + 12 + 4 * i);
        }
        for (int i = 0; i < 4; ++i) {
            s.color[i] = row[24 + i] / 255.f;
            s.rotation[i] = (row[28 + i] - 128) / 128.f;
        }
        if (!detail::validSplat(s)) {
            error = "Invalid .splat position, scale or quaternion";
            return false;
        }
        bytes = bytes.subspan(32);
    }
    return true;
}

size_t scalarSize(std::string_view type) {
    if (type == "char" || type == "uchar" || type == "int8" || type == "uint8") return 1;
    if (type == "short" || type == "ushort" || type == "int16" || type == "uint16") return 2;
    if (type == "int" || type == "uint" || type == "int32" || type == "uint32" ||
        type == "float" || type == "float32") return 4;
    if (type == "double" || type == "float64") return 8;
    return 0;
}

std::string_view takeLine(std::string_view& text) {
    auto line = text.substr(0, text.find('\n'));
    text.remove_prefix(std::min(line.size() + 1, text.size()));
    if (line.ends_with('\r')) line.remove_suffix(1);
    return line;
}

bool decodePly(std::span<const uint8_t> bytes, std::vector<GaussianSplat>& out,
               std::string& error) {
    constexpr std::array<std::string_view, 14> names{
        "x", "y", "z", "scale_0", "scale_1", "scale_2", "rot_0", "rot_1", "rot_2",
        "rot_3", "f_dc_0", "f_dc_1", "f_dc_2", "opacity"
    };
    constexpr size_t missing = std::string_view::npos;
    std::array<size_t, names.size()> offsets;
    offsets.fill(missing);
    if (bytes.empty()) {
        error = "Empty PLY";
        return false;
    }
    std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    error = "Expected PLY 1.0, ASCII or binary little-endian";
    if (takeLine(text) != "ply") return false;
    const auto format = takeLine(text);
    const bool ascii = format == "format ascii 1.0";
    if (!ascii && format != "format binary_little_endian 1.0") return false;

    size_t count = 0, stride = 0;
    bool vertices = false, ended = false;
    error = "Expected a nonempty vertex element first in PLY";
    while (!text.empty()) {
        std::istringstream line{std::string(takeLine(text))};
        line.imbue(std::locale::classic());
        std::string keyword, type, name;
        line >> keyword;
        if (keyword == "end_header") {
            ended = true;
            break;
        }
        if (keyword == "element") {
            if (!(line >> name)) return false;
            vertices = name == "vertex";
            if (!count) {
                if (!vertices || !(line >> count) || !count) return false;
            } else if (vertices) {
                error = "Duplicate PLY vertex element";
                return false;
            }
        } else if (vertices && keyword == "property") {
            if (!(line >> type >> name) || !scalarSize(type)) {
                error = "Unsupported PLY vertex property";
                return false;
            }
            auto it = std::find(names.begin(), names.end(), name);
            if (it != names.end()) {
                auto& offset = offsets[it - names.begin()];
                if (offset != missing || (type != "float" && type != "float32")) {
                    error = "Expected a single float PLY property for " + name;
                    return false;
                }
                offset = stride;
            }
            stride += ascii ? 1 : scalarSize(type);
        }
    }
    if (!ended) {
        error = "Missing PLY end_header";
        return false;
    }
    if (!count) return false;
    for (size_t i = 0; i < names.size(); ++i) {
        if (offsets[i] == missing) {
            error = "Missing 3DGS PLY property " + std::string(names[i]);
            return false;
        }
    }
    error = "Truncated or malformed PLY vertex data";
    if (count > text.size() / stride) return false;
    std::vector<float> fields(ascii ? stride : 0);
    out.resize(count);
    for (auto& s : out) {
        if (ascii) {
            std::istringstream line{std::string(takeLine(text))};
            line.imbue(std::locale::classic());
            for (float& field : fields) if (!(line >> field)) return false;
        }
        std::array<float, names.size()> values;
        for (size_t i = 0; i < names.size(); ++i) {
            values[i] = ascii ? fields[offsets[i]]
                              : readFloat(reinterpret_cast<const uint8_t*>(text.data()) + offsets[i]);
            if (!std::isfinite(values[i])) return false;
        }
        for (int i = 0; i < 3; ++i) {
            s.center[i] = values[i];
            s.scale[i] = std::exp(values[3 + i]);
            s.color[i] = std::clamp(0.5f + 0.28209479f * values[10 + i], 0.f, 1.f);
        }
        for (int i = 0; i < 4; ++i) s.rotation[i] = values[6 + i];
        s.color[3] = 1.f / (1.f + std::exp(-values[13]));
        if (!detail::validSplat(s)) return false;
        if (!ascii) text.remove_prefix(stride);
    }
    return true;
}

} // namespace

std::vector<GaussianSplat> decodeGaussianSplats(std::span<const uint8_t> bytes,
                                                GaussianSplatFormat format, std::string& error) {
    std::vector<GaussianSplat> out;
    bool ok = format == GaussianSplatFormat::Ply ? decodePly(bytes, out, error)
                                                 : decodeSplat(bytes, out, error);
    if (!ok) return {};
    error.clear();
    return out;
}

} // namespace mgfx
