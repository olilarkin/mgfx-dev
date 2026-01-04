// Copyright 2019 Google LLC.
// Use of this source code is governed by a BSD-style license that can be found in the LICENSE file.
//
// MGFX: This is a modified version of Skia's skplaintexteditor module.
// Original source: https://skia.googlesource.com/skia/+/refs/heads/main/modules/skplaintexteditor/

#include "include/core/SkFont.h"
#include "include/core/SkTextBlob.h"

#include <cstddef>
#include <vector>

namespace mgfx {

struct ShapeResult {
    sk_sp<SkTextBlob> blob;
    std::vector<std::size_t> lineBreakOffsets;
    std::vector<SkRect> glyphBounds;
    std::vector<bool> wordBreaks;
    int verticalAdvance;
};

ShapeResult Shape(const char* ut8text,
                  size_t textByteLen,
                  const SkFont& font,
                  sk_sp<SkFontMgr> fontMgr,
                  const char* locale,
                  float width);

}  // namespace mgfx
