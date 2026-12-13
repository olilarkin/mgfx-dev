#pragma once

/**
 * @file showcase_config.h
 * @brief JSON configuration parsing for showcase player
 */

#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_shader.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace mgfx {

/// Slide content type
enum class SlideType {
    Shader,      ///< SkSL runtime shader
    JavaScript,  ///< JS Canvas2D script
    Markdown,    ///< Rich text via SkParagraph
    Image        ///< Static image display
};

/// Image fit mode for image slides
enum class ImageFit {
    Contain,  ///< Scale to fit inside bounds (letterboxing)
    Cover,    ///< Scale to cover bounds (may crop)
    Fill      ///< Stretch to fill bounds
};

/// Configuration for a single slide
struct SlideConfig {
    std::string id;                                    ///< Unique slide identifier
    SlideType type = SlideType::Shader;               ///< Slide content type
    std::string source;                                ///< Path to resource (shader/script/markdown/image)
    float duration = 5.0f;                             ///< Duration in seconds
    float transitionDuration = 0.5f;                   ///< Transition duration (overrides default)
    uint32_t backgroundColor = 0xFF1a1a2e;             ///< Background color (ARGB)
    std::unordered_map<std::string, float> uniforms;  ///< Custom shader uniforms
    ImageFit imageFit = ImageFit::Contain;            ///< Image fitting mode

    /// Parse transition override (uses default if not specified)
    bool hasTransitionOverride = false;
};

/// Configuration for the entire showcase
struct ShowcaseConfig {
    std::string title = "Showcase";                   ///< Showcase title
    std::vector<SlideConfig> slides;                  ///< Ordered list of slides
    float defaultTransitionDuration = 0.5f;           ///< Default crossfade duration
    bool loop = true;                                 ///< Loop back to start when finished

    /// Load configuration from a JSON file
    /// @param path Path to JSON file (supports res:// paths)
    /// @param resources ResourceManager for loading the file
    /// @return Result containing config or error message
    static Result<ShowcaseConfig> LoadFromFile(const std::string& path, ResourceManager& resources);

    /// Load configuration from JSON string
    /// @param json JSON string content
    /// @return Result containing config or error message
    static Result<ShowcaseConfig> LoadFromString(const std::string& json);

    /// Calculate total duration of all slides (including transitions)
    float totalDuration() const;

    /// Get start time for a slide by index
    float getSlideStartTime(size_t slideIndex) const;
};

/// Parse a color string (hex format: #RRGGBB or #AARRGGBB)
/// Returns default color on parse failure
uint32_t parseColorString(const std::string& colorStr, uint32_t defaultColor = 0xFF1a1a2e);

/// Convert SlideType to string for debugging
const char* slideTypeToString(SlideType type);

}  // namespace mgfx
