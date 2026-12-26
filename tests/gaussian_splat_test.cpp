#include <mgfx/mgfx_gaussian_splat.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>

using namespace mgfx;

namespace {

void appendFloat(std::vector<uint8_t>& bytes, float value) {
    auto bits = std::bit_cast<uint32_t>(value);
    for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(bits >> (8 * i)));
}

bool closeTo(float a, float b) {
    return std::abs(a - b) < 1e-5f;
}

} // namespace

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* message) {
        if (!ok) {
            std::cerr << message << '\n';
            ++failures;
        }
    };
    std::string error;
    auto readPly = [&](const std::vector<uint8_t>& bytes) {
        return decodeGaussianSplats(bytes, GaussianSplatFormat::Ply, error);
    };
    auto header = [](std::string format, std::string count) {
        std::string text = "ply\r\nformat " + format + " 1.0\r\nelement vertex " + count +
                           "\r\nproperty uchar extra\r\n";
        for (auto name : {"opacity", "y", "x", "z", "f_dc_1", "f_dc_0", "f_dc_2", "rot_2",
                          "rot_3", "rot_1", "rot_0", "scale_2", "scale_1", "scale_0", "f_rest_0"}) {
            text += std::string("property float ") + name + "\r\n";
        }
        text += "element face 0\r\nproperty list uchar int vertex_indices\r\nend_header\r\n";
        return std::vector<uint8_t>(text.begin(), text.end());
    };
    auto binary = header("binary_little_endian", "1");
    binary.push_back(71);
    for (float v : {0.f, 2.f, 1.f, -3.f, -1.f, 1.f, 3.f, 0.f, 1.f, 0.f, 1.f, -1.f, 0.f,
                    std::log(2.f), 91.f}) appendFloat(binary, v);
    auto ascii = header("ascii", "1");
    std::string row = "71 0 2 1 -3 -1 1 3 0 1 0 1 -1 0 0.69314718 91\n";
    ascii.insert(ascii.end(), row.begin(), row.end());
    for (auto& bytes : {binary, ascii}) {
        auto model = readPly(bytes);
        check(model.size() == 1 && error.empty(), "valid 3DGS PLY rejected");
        if (model.empty()) continue;
        auto& s = model[0];
        check(s.center[0] == 1 && s.center[2] == -3 && s.rotation[3] == 1, "PLY layout");
        check(closeTo(s.scale[0], 2) && closeTo(s.scale[2], std::exp(-1.f)), "log scale");
        check(closeTo(s.color[0], 0.78209479f) && closeTo(s.color[1], 0.21790521f) &&
              s.color[2] == 1 && s.color[3] == 0.5f, "DC color and sigmoid opacity");
    }
    auto missing = ascii;
    const std::string opacity = "opacity";
    auto field = std::search(missing.begin(), missing.end(), opacity.begin(), opacity.end());
    if (field == missing.end()) return 1;
    *field = 'X';
    check(readPly(missing).empty() && error.find(opacity) != std::string::npos, "missing property");
    binary.pop_back();
    check(readPly(binary).empty() && !error.empty(), "truncated binary");
    check(readPly(header("ascii", "999999999")).empty(), "oversized vertex count");
    check(readPly(header("binary_big_endian", "1")).empty(), "unsupported endianness");
    ascii.resize(ascii.size() - 10);
    check(readPly(ascii).empty(), "truncated ASCII");
    std::vector<uint8_t> data;
    auto readSplat = [&]() { return decodeGaussianSplats(data, GaussianSplatFormat::Splat, error); };
    check(readSplat().empty() && !error.empty(), "empty .splat");
    for (float v : {1.f, -2.f, 3.f, .2f, .3f, .4f}) appendFloat(data, v);
    data.insert(data.end(), {0, 255, 0, 128, 255, 128, 64, 128});
    auto cloud = readSplat();
    check(cloud.size() == 1 && cloud[0].center[1] == -2 && cloud[0].scale[2] == .4f &&
          cloud[0].rotation[2] == -.5f && cloud[0].color[1] == 1 &&
          closeTo(cloud[0].color[3], 128.f / 255), ".splat layout");
    data[28] = data[30] = 128;
    check(readSplat().empty(), "zero quaternion");
    data[28] = 255;
    data[3] = 0x7f;
    data[2] = 0xc0;
    check(readSplat().empty(), "non-finite position");
    data.pop_back();
    check(readSplat().empty(), "partial .splat record");
    return failures ? 1 : 0;
}
