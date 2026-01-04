// Copyright 2019 Google LLC.
// Use of this source code is governed by a BSD-style license that can be found in the LICENSE file.
//
// MGFX: This is a modified version of Skia's skplaintexteditor module.
// Original source: https://skia.googlesource.com/skia/+/refs/heads/main/modules/skplaintexteditor/

#ifndef stringview_DEFINED
#define stringview_DEFINED

#include <cstddef>

namespace mgfx {

template <typename T>
struct Span {
    T* data;
    std::size_t size;
};

using StringView = Span<const char>;

}  // namespace mgfx
#endif  // stringview_DEFINED
