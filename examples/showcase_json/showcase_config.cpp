#include "showcase_config.h"

#include <choc/text/choc_JSON.h>

#include <algorithm>
#include <charconv>
#include <cstdio>

namespace mgfx {

uint32_t parseColorString(const std::string& colorStr, uint32_t defaultColor) {
    if (colorStr.empty() || colorStr[0] != '#') {
        return defaultColor;
    }

    std::string hex = colorStr.substr(1);
    uint32_t value = 0;

    auto result = std::from_chars(hex.data(), hex.data() + hex.size(), value, 16);
    if (result.ec != std::errc{}) {
        return defaultColor;
    }

    // #RRGGBB -> 0xFFRRGGBB
    if (hex.size() == 6) {
        return 0xFF000000 | value;
    }
    // #AARRGGBB -> 0xAARRGGBB
    if (hex.size() == 8) {
        return value;
    }

    return defaultColor;
}

const char* slideTypeToString(SlideType type) {
    switch (type) {
        case SlideType::Shader: return "shader";
        case SlideType::JavaScript: return "javascript";
        case SlideType::Markdown: return "markdown";
        case SlideType::Image: return "image";
    }
    return "unknown";
}

static SlideType parseSlideType(const std::string& typeStr) {
    if (typeStr == "shader") return SlideType::Shader;
    if (typeStr == "javascript" || typeStr == "js") return SlideType::JavaScript;
    if (typeStr == "markdown" || typeStr == "md") return SlideType::Markdown;
    if (typeStr == "image" || typeStr == "img") return SlideType::Image;
    return SlideType::Shader;  // Default
}

static ImageFit parseImageFit(const std::string& fitStr) {
    if (fitStr == "cover") return ImageFit::Cover;
    if (fitStr == "fill") return ImageFit::Fill;
    return ImageFit::Contain;  // Default
}

Result<ShowcaseConfig> ShowcaseConfig::LoadFromFile(const std::string& path, ResourceManager& resources) {
    std::string content = resources.loadString(path);
    if (content.empty()) {
        return Result<ShowcaseConfig>{{}, "Failed to load config file: " + path};
    }
    return LoadFromString(content);
}

Result<ShowcaseConfig> ShowcaseConfig::LoadFromString(const std::string& json) {
    try {
        auto root = choc::json::parse(json);

        ShowcaseConfig config;

        // Parse top-level properties
        if (root.hasObjectMember("title")) {
            config.title = root["title"].toString();
        }
        if (root.hasObjectMember("defaultTransitionDuration")) {
            config.defaultTransitionDuration = static_cast<float>(root["defaultTransitionDuration"].getWithDefault<double>(0.5));
        }
        if (root.hasObjectMember("loop")) {
            config.loop = root["loop"].getWithDefault<bool>(true);
        }

        // Parse slides array
        if (!root.hasObjectMember("slides")) {
            return Result<ShowcaseConfig>{{}, "Config missing 'slides' array"};
        }

        auto slidesArray = root["slides"];
        if (!slidesArray.isArray()) {
            return Result<ShowcaseConfig>{{}, "'slides' must be an array"};
        }

        for (uint32_t i = 0; i < slidesArray.size(); ++i) {
            auto slideObj = slidesArray[i];
            SlideConfig slide;

            // Required: id
            if (slideObj.hasObjectMember("id")) {
                slide.id = slideObj["id"].toString();
            } else {
                slide.id = "slide_" + std::to_string(i);
            }

            // Required: type
            if (slideObj.hasObjectMember("type")) {
                slide.type = parseSlideType(slideObj["type"].toString());
            }

            // Source path based on type
            switch (slide.type) {
                case SlideType::Shader:
                    if (slideObj.hasObjectMember("shader")) {
                        slide.source = slideObj["shader"].toString();
                    }
                    break;
                case SlideType::JavaScript:
                    if (slideObj.hasObjectMember("script")) {
                        slide.source = slideObj["script"].toString();
                    }
                    break;
                case SlideType::Markdown:
                    if (slideObj.hasObjectMember("content")) {
                        slide.source = slideObj["content"].toString();
                    }
                    break;
                case SlideType::Image:
                    if (slideObj.hasObjectMember("image")) {
                        slide.source = slideObj["image"].toString();
                    }
                    break;
            }

            // Duration
            if (slideObj.hasObjectMember("duration")) {
                slide.duration = static_cast<float>(slideObj["duration"].getWithDefault<double>(5.0));
            }

            // Transition duration override
            if (slideObj.hasObjectMember("transitionDuration")) {
                slide.transitionDuration = static_cast<float>(slideObj["transitionDuration"].getWithDefault<double>(0.5));
                slide.hasTransitionOverride = true;
            } else {
                slide.transitionDuration = config.defaultTransitionDuration;
            }

            // Background color
            if (slideObj.hasObjectMember("background")) {
                slide.backgroundColor = parseColorString(slideObj["background"].toString());
            }

            // Image fit mode
            if (slideObj.hasObjectMember("fit")) {
                slide.imageFit = parseImageFit(slideObj["fit"].toString());
            }

            // Custom uniforms for shaders
            if (slideObj.hasObjectMember("uniforms")) {
                auto uniformsObj = slideObj["uniforms"];
                if (uniformsObj.isObject()) {
                    for (uint32_t j = 0; j < uniformsObj.size(); ++j) {
                        auto member = uniformsObj.getObjectMemberAt(j);
                        if (member.value.isFloat() || member.value.isInt()) {
                            slide.uniforms[std::string(member.name)] =
                                static_cast<float>(member.value.getWithDefault<double>(0.0));
                        }
                    }
                }
            }

            config.slides.push_back(std::move(slide));
        }

        if (config.slides.empty()) {
            return Result<ShowcaseConfig>{{}, "No slides defined in config"};
        }

        return Result<ShowcaseConfig>{std::move(config), ""};

    } catch (const choc::json::ParseError& e) {
        char buf[256];
        std::snprintf(buf, sizeof(buf), "JSON parse error at line %zu, col %zu: %s",
                     e.lineAndColumn.line, e.lineAndColumn.column, e.what());
        return Result<ShowcaseConfig>{{}, std::string(buf)};
    } catch (const std::exception& e) {
        return Result<ShowcaseConfig>{{}, std::string("Error parsing config: ") + e.what()};
    }
}

float ShowcaseConfig::totalDuration() const {
    float total = 0.0f;
    for (const auto& slide : slides) {
        total += slide.duration;
    }
    return total;
}

float ShowcaseConfig::getSlideStartTime(size_t slideIndex) const {
    float startTime = 0.0f;
    for (size_t i = 0; i < slideIndex && i < slides.size(); ++i) {
        startTime += slides[i].duration;
    }
    return startTime;
}

}  // namespace mgfx
