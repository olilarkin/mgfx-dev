#pragma once

/**
 * @ingroup Text
 * @file mgfx_fonts.h
 * @brief System font enumeration and style information
 */

#include "mgfx_types.h"  // for MGFX_API
#include <string>
#include <vector>

namespace mgfx {

/// Information about a font style variant
struct FontStyle {
    std::string name;   ///< Style name (e.g., "Regular", "Bold Italic")
    int weight;         ///< Weight 100-900 (400=Regular, 700=Bold)
    int width;          ///< Width 1-9 (5=Normal)
    bool italic;        ///< Whether the style is italic/oblique
};

/// Get all font family names available on the system
/// @return Vector of font family names sorted alphabetically
MGFX_API std::vector<std::string> enumerateFontFamilies();

/// Get available styles for a specific font family
/// @param family The font family name
/// @return Vector of FontStyle describing available variants
MGFX_API std::vector<FontStyle> getFontStyles(const std::string& family);

} // namespace mgfx
