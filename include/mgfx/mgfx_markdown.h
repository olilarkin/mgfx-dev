#pragma once

/**
 * @file mgfx_markdown.h
 * @brief Markdown rendering using cmark parser and SkParagraph
 *
 * This module provides CommonMark-compliant markdown rendering using
 * the cmark parser library and Skia's SkParagraph for rich text layout.
 *
 * Features:
 * - CommonMark-compliant parsing
 * - Customizable themes (colors, fonts, sizes)
 * - Support for headings, emphasis, code, links, lists, blockquotes
 * - Block-level rendering for scrolling/pagination
 *
 * @see mgfx::MarkdownRenderer
 * @see mgfx::MarkdownTheme
 */

#ifdef MGFX_HAS_SKPARAGRAPH

#include "mgfx_types.h"
#include "mgfx_paragraph.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>

// Forward declarations
class SkCanvas;

namespace mgfx {

class Canvas2D;

/**
 * @brief Theme configuration for markdown rendering
 *
 * Customizes fonts, colors, sizes, and spacing for rendered markdown.
 */
struct MGFX_API MarkdownTheme {
    // === Fonts ===
    std::string bodyFont = "sans-serif";      ///< Font for body text
    std::string headingFont = "sans-serif";   ///< Font for headings
    std::string codeFont = "monospace";       ///< Font for code spans and blocks

    // === Base sizes ===
    float baseFontSize = 16.0f;               ///< Base font size for body text
    float lineHeightMultiplier = 1.4f;        ///< Line height as multiple of font size

    /// Heading size multipliers (H1-H6)
    float headingScale[6] = {2.0f, 1.5f, 1.25f, 1.125f, 1.0f, 0.875f};

    // === Colors (ARGB format) ===
    uint32_t textColor = 0xFFE0E0E0;          ///< Body text color
    uint32_t headingColor = 0xFFFFFFFF;       ///< Heading text color
    uint32_t linkColor = 0xFF4A9EFF;          ///< Link text color
    uint32_t codeColor = 0xFFE0E0E0;          ///< Inline code text color
    uint32_t codeBackground = 0x40505050;     ///< Inline code background
    uint32_t codeBlockColor = 0xFFD0D0D0;     ///< Code block text color
    uint32_t codeBlockBackground = 0xFF2A2A2A;///< Code block background
    uint32_t blockquoteColor = 0xFFAAAAAA;    ///< Blockquote text color
    uint32_t blockquoteBorder = 0xFF4A9EFF;   ///< Blockquote left border color
    uint32_t hrColor = 0xFF404040;            ///< Horizontal rule color

    // === Spacing (in pixels) ===
    float paragraphSpacing = 12.0f;           ///< Space between paragraphs
    float headingSpacingAbove = 24.0f;        ///< Space above headings
    float headingSpacingBelow = 8.0f;         ///< Space below headings
    float listIndent = 24.0f;                 ///< Indentation per list level
    float blockquoteIndent = 16.0f;           ///< Blockquote left padding
    float blockquoteBorderWidth = 3.0f;       ///< Blockquote border thickness
    float codeBlockPadding = 12.0f;           ///< Padding inside code blocks
    float hrThickness = 1.0f;                 ///< Horizontal rule thickness
    float hrMargin = 16.0f;                   ///< Margin above/below HR

    // === List markers ===
    std::string bulletMarker = "\xE2\x80\xA2 "; ///< Bullet point (• followed by space)

    /// Create a dark theme (default)
    static MarkdownTheme Dark();

    /// Create a light theme
    static MarkdownTheme Light();

    /// Create a GitHub-style theme
    static MarkdownTheme GitHub();
};

/**
 * @brief Type of rendered markdown block
 */
enum class MarkdownBlockType {
    Paragraph,      ///< Normal paragraph
    Heading,        ///< H1-H6 heading
    CodeBlock,      ///< Fenced or indented code block
    BlockQuote,     ///< Blockquote container
    ListItem,       ///< List item (ordered or unordered)
    ThematicBreak,  ///< Horizontal rule (---, ***, ___)
    HtmlBlock       ///< Raw HTML block (rendered as-is or skipped)
};

/**
 * @brief A clickable link region within rendered markdown
 */
struct MGFX_API LinkRegion {
    std::string url;                          ///< The link URL
    float x = 0, y = 0;                       ///< Top-left position (relative to block)
    float width = 0, height = 0;              ///< Size of the link region

    /// Check if a point is inside this link region
    bool contains(float px, float py) const {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};

/**
 * @brief A rendered markdown block ready for painting
 *
 * Each block represents a top-level element in the rendered document:
 * paragraphs, headings, code blocks, etc.
 */
struct MGFX_API MarkdownBlock {
    MarkdownBlockType type = MarkdownBlockType::Paragraph;
    std::unique_ptr<Paragraph> paragraph;     ///< The laid-out paragraph (null for HR)
    float marginTop = 0;                      ///< Space above this block
    float marginBottom = 0;                   ///< Space below this block
    float indentLeft = 0;                     ///< Left indentation
    float backgroundPadding = 0;              ///< Padding for background fill
    uint32_t backgroundColor = 0;             ///< Background color (0 = none)
    int headingLevel = 0;                     ///< 1-6 for headings, 0 otherwise
    int listDepth = 0;                        ///< Nesting depth for list items
    bool isOrderedList = false;               ///< True for numbered lists
    int listIndex = 0;                        ///< 1-based index for ordered lists
    std::vector<LinkRegion> links;            ///< Clickable link regions in this block

    /// Get the total height including margins
    float totalHeight() const;
};

/**
 * @brief Markdown renderer using cmark and SkParagraph
 *
 * Parses CommonMark markdown and renders it to a series of blocks
 * that can be painted to a canvas.
 *
 * Example usage:
 * @code
 * mgfx::MarkdownRenderer renderer;
 * auto blocks = renderer.render(markdownText, width);
 *
 * float y = 0;
 * for (const auto& block : blocks) {
 *     if (block.paragraph) {
 *         block.paragraph->paint(canvas, x + block.indentLeft, y);
 *     }
 *     y += block.totalHeight();
 * }
 * @endcode
 */
class MGFX_API MarkdownRenderer {
public:
    /// Create renderer with optional theme
    explicit MarkdownRenderer(const MarkdownTheme& theme = MarkdownTheme::Dark());
    ~MarkdownRenderer();

    // Non-copyable, movable
    MarkdownRenderer(const MarkdownRenderer&) = delete;
    MarkdownRenderer& operator=(const MarkdownRenderer&) = delete;
    MarkdownRenderer(MarkdownRenderer&&) noexcept;
    MarkdownRenderer& operator=(MarkdownRenderer&&) noexcept;

    /**
     * @brief Parse and render markdown to blocks
     * @param markdown UTF-8 markdown text
     * @param width Layout width for text wrapping
     * @return Vector of rendered blocks
     */
    std::vector<MarkdownBlock> render(std::string_view markdown, float width);

    /**
     * @brief Convenience: render and paint all blocks
     * @param canvas Target canvas
     * @param markdown UTF-8 markdown text
     * @param x Left edge position
     * @param y Top position
     * @param width Layout width
     * @return Total height of rendered content
     */
    float paint(SkCanvas* canvas, std::string_view markdown,
                float x, float y, float width);

    /**
     * @brief Paint to Canvas2D
     */
    float paint(Canvas2D& ctx, std::string_view markdown,
                float x, float y, float width);

    /**
     * @brief Paint pre-rendered blocks
     * @param canvas Target canvas
     * @param blocks Blocks from render()
     * @param x Left edge position
     * @param y Top position
     * @return Total height painted
     */
    float paintBlocks(SkCanvas* canvas, const std::vector<MarkdownBlock>& blocks,
                      float x, float y);

    /// Get current theme
    const MarkdownTheme& theme() const;

    /// Set theme (affects subsequent render calls)
    void setTheme(const MarkdownTheme& theme);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/**
 * @brief Calculate total height of rendered blocks
 * @param blocks Vector of markdown blocks
 * @return Total height including all margins
 */
MGFX_API float calculateMarkdownHeight(const std::vector<MarkdownBlock>& blocks);

/**
 * @brief Find a link at the given position in rendered markdown
 * @param blocks Vector of rendered blocks
 * @param x X position relative to content origin
 * @param y Y position relative to content origin (accounting for scroll)
 * @param blockX X offset where blocks are rendered
 * @param blockY Y offset where blocks are rendered
 * @return Pointer to link URL if found, nullptr otherwise
 */
MGFX_API const std::string* hitTestLink(const std::vector<MarkdownBlock>& blocks,
                                        float x, float y,
                                        float blockX, float blockY);

} // namespace mgfx

#endif // MGFX_HAS_SKPARAGRAPH
