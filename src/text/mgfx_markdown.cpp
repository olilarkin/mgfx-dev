#ifdef MGFX_HAS_SKPARAGRAPH

#include "mgfx_markdown.h"
#include "mgfx_canvas.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"

#include <cmark.h>

#include <stack>
#include <cstdio>

namespace mgfx {

// ============================================================================
// MarkdownTheme presets
// ============================================================================

MarkdownTheme MarkdownTheme::Dark() {
    return MarkdownTheme{}; // Default is dark
}

MarkdownTheme MarkdownTheme::Light() {
    MarkdownTheme theme;
    theme.textColor = 0xFF333333;
    theme.headingColor = 0xFF000000;
    theme.linkColor = 0xFF0066CC;
    theme.codeColor = 0xFF333333;
    theme.codeBackground = 0x20000000;
    theme.codeBlockColor = 0xFF333333;
    theme.codeBlockBackground = 0xFFF5F5F5;
    theme.blockquoteColor = 0xFF666666;
    theme.blockquoteBorder = 0xFFDDDDDD;
    theme.hrColor = 0xFFDDDDDD;
    return theme;
}

MarkdownTheme MarkdownTheme::GitHub() {
    MarkdownTheme theme;
    theme.bodyFont = "system-ui";
    theme.headingFont = "system-ui";
    theme.codeFont = "ui-monospace";
    theme.textColor = 0xFF24292F;
    theme.headingColor = 0xFF24292F;
    theme.linkColor = 0xFF0969DA;
    theme.codeColor = 0xFF24292F;
    theme.codeBackground = 0x15636C76;
    theme.codeBlockColor = 0xFF24292F;
    theme.codeBlockBackground = 0xFFF6F8FA;
    theme.blockquoteColor = 0xFF57606A;
    theme.blockquoteBorder = 0xFFD0D7DE;
    theme.hrColor = 0xFFD8DEE4;
    theme.headingScale[0] = 2.0f;
    theme.headingScale[1] = 1.5f;
    theme.headingScale[2] = 1.25f;
    theme.headingScale[3] = 1.0f;
    theme.headingScale[4] = 0.875f;
    theme.headingScale[5] = 0.85f;
    return theme;
}

// ============================================================================
// MarkdownBlock
// ============================================================================

float MarkdownBlock::totalHeight() const {
    float h = marginTop + marginBottom;
    if (paragraph) {
        h += paragraph->height() + backgroundPadding * 2;
    }
    return h;
}

// ============================================================================
// MarkdownRenderer Implementation
// ============================================================================

struct MarkdownRenderer::Impl {
    MarkdownTheme theme;

    // State during AST traversal
    struct RenderState {
        std::vector<MarkdownBlock> blocks;
        float width = 0;

        // Current paragraph being built
        std::unique_ptr<ParagraphBuilder> builder;
        MarkdownBlockType currentBlockType = MarkdownBlockType::Paragraph;
        int currentHeadingLevel = 0;

        // Style stack for inline formatting
        struct StyleState {
            bool bold = false;
            bool italic = false;
            bool code = false;
            bool link = false;
            std::string linkUrl;
        };
        std::stack<StyleState> styleStack;

        // List state
        struct ListState {
            bool ordered = false;
            int index = 0;
            int depth = 0;
        };
        std::stack<ListState> listStack;

        // Blockquote nesting
        int blockquoteDepth = 0;

        // Link tracking
        size_t textPosition = 0;  // Current character position in paragraph
        struct PendingLink {
            std::string url;
            size_t startPos;
            size_t endPos;
        };
        std::vector<PendingLink> pendingLinks;
        size_t currentLinkStart = 0;  // Start position of current link

        StyleState currentStyle() const {
            if (styleStack.empty()) return {};
            return styleStack.top();
        }

        void resetParagraphState() {
            textPosition = 0;
            pendingLinks.clear();
            currentLinkStart = 0;
        }
    };

    TextStyleSpan makeTextStyle(const RenderState& state) const {
        TextStyleSpan style;
        auto current = state.currentStyle();

        // Determine font
        if (current.code) {
            style.fontFamily = theme.codeFont;
            style.color = theme.codeColor;
            style.backgroundColor = theme.codeBackground;
        } else if (state.currentBlockType == MarkdownBlockType::Heading) {
            style.fontFamily = theme.headingFont;
            int level = std::clamp(state.currentHeadingLevel - 1, 0, 5);
            style.fontSize = theme.baseFontSize * theme.headingScale[level];
            style.color = theme.headingColor;
            style.bold = true;
        } else if (state.currentBlockType == MarkdownBlockType::CodeBlock) {
            style.fontFamily = theme.codeFont;
            style.fontSize = theme.baseFontSize * 0.9f;
            style.color = theme.codeBlockColor;
        } else if (state.blockquoteDepth > 0) {
            style.fontFamily = theme.bodyFont;
            style.fontSize = theme.baseFontSize;
            style.color = theme.blockquoteColor;
            style.italic = true;
        } else {
            style.fontFamily = theme.bodyFont;
            style.fontSize = theme.baseFontSize;
            style.color = theme.textColor;
        }

        // Apply inline styles
        if (current.bold) style.bold = true;
        if (current.italic) style.italic = true;
        if (current.link) {
            style.color = theme.linkColor;
            style.decoration = TextDecoration::Underline;
            style.decorationColor = theme.linkColor;
        }

        return style;
    }

    void startParagraph(RenderState& state, MarkdownBlockType type, int headingLevel = 0) {
        ParagraphStyleConfig config;
        config.lineHeightMultiplier = theme.lineHeightMultiplier;

        state.builder = std::make_unique<ParagraphBuilder>(config);
        state.currentBlockType = type;
        state.currentHeadingLevel = headingLevel;

        // Push initial style
        state.styleStack = {};
        state.styleStack.push({});
    }

    void finishParagraph(RenderState& state) {
        if (!state.builder) return;

        MarkdownBlock block;
        block.type = state.currentBlockType;
        block.headingLevel = state.currentHeadingLevel;

        // Set margins based on block type
        switch (state.currentBlockType) {
            case MarkdownBlockType::Heading:
                block.marginTop = theme.headingSpacingAbove;
                block.marginBottom = theme.headingSpacingBelow;
                break;
            case MarkdownBlockType::CodeBlock:
                block.marginTop = theme.paragraphSpacing;
                block.marginBottom = theme.paragraphSpacing;
                block.backgroundColor = theme.codeBlockBackground;
                block.backgroundPadding = theme.codeBlockPadding;
                break;
            case MarkdownBlockType::BlockQuote:
                block.marginTop = theme.paragraphSpacing / 2;
                block.marginBottom = theme.paragraphSpacing / 2;
                block.indentLeft = theme.blockquoteIndent;
                break;
            case MarkdownBlockType::ListItem:
                block.marginTop = 4;
                block.marginBottom = 4;
                if (!state.listStack.empty()) {
                    block.listDepth = state.listStack.top().depth;
                    block.isOrderedList = state.listStack.top().ordered;
                    block.listIndex = state.listStack.top().index;
                    block.indentLeft = theme.listIndent * block.listDepth;
                }
                break;
            default:
                block.marginTop = theme.paragraphSpacing / 2;
                block.marginBottom = theme.paragraphSpacing / 2;
                break;
        }

        // Account for blockquote indentation
        if (state.blockquoteDepth > 0) {
            block.indentLeft += theme.blockquoteIndent * state.blockquoteDepth;
        }

        // Build and layout paragraph
        block.paragraph = state.builder->build();
        float layoutWidth = state.width - block.indentLeft - block.backgroundPadding * 2;
        if (layoutWidth > 0) {
            block.paragraph->layout(layoutWidth);
        }

        // Extract link bounds after layout
        for (const auto& pending : state.pendingLinks) {
            auto rects = block.paragraph->getRectsForRange(pending.startPos, pending.endPos);
            for (const auto& rect : rects) {
                LinkRegion link;
                link.url = pending.url;
                link.x = rect.x;
                link.y = rect.y;
                link.width = rect.width;
                link.height = rect.height;
                block.links.push_back(std::move(link));
            }
        }

        state.blocks.push_back(std::move(block));
        state.builder.reset();
        state.currentBlockType = MarkdownBlockType::Paragraph;
        state.currentHeadingLevel = 0;
        state.resetParagraphState();
    }

    void addText(RenderState& state, const char* text) {
        if (!state.builder || !text) return;

        auto style = makeTextStyle(state);
        state.builder->pushStyle(style);
        state.builder->addText(text);
        state.builder->pop();

        // Track text position for link bounds
        state.textPosition += strlen(text);
    }

    void processNode(RenderState& state, cmark_node* node, cmark_event_type evType) {
        cmark_node_type nodeType = cmark_node_get_type(node);
        bool entering = (evType == CMARK_EVENT_ENTER);

        switch (nodeType) {
            case CMARK_NODE_DOCUMENT:
                // No action needed
                break;

            case CMARK_NODE_PARAGRAPH:
                if (entering) {
                    // Don't start new paragraph if inside list item (list item handles it)
                    if (state.listStack.empty()) {
                        startParagraph(state, MarkdownBlockType::Paragraph);
                    }
                } else {
                    if (state.listStack.empty()) {
                        finishParagraph(state);
                    }
                }
                break;

            case CMARK_NODE_HEADING:
                if (entering) {
                    int level = cmark_node_get_heading_level(node);
                    startParagraph(state, MarkdownBlockType::Heading, level);
                } else {
                    finishParagraph(state);
                }
                break;

            case CMARK_NODE_CODE_BLOCK: {
                if (entering) {
                    startParagraph(state, MarkdownBlockType::CodeBlock);
                    const char* literal = cmark_node_get_literal(node);
                    if (literal) {
                        // Trim trailing newline if present
                        std::string code(literal);
                        while (!code.empty() && code.back() == '\n') {
                            code.pop_back();
                        }
                        addText(state, code.c_str());
                    }
                    finishParagraph(state);
                }
                break;
            }

            case CMARK_NODE_BLOCK_QUOTE:
                if (entering) {
                    state.blockquoteDepth++;
                } else {
                    state.blockquoteDepth--;
                }
                break;

            case CMARK_NODE_LIST:
                if (entering) {
                    RenderState::ListState ls;
                    ls.ordered = (cmark_node_get_list_type(node) == CMARK_ORDERED_LIST);
                    ls.index = cmark_node_get_list_start(node);
                    ls.depth = static_cast<int>(state.listStack.size()) + 1;
                    state.listStack.push(ls);
                } else {
                    if (!state.listStack.empty()) {
                        state.listStack.pop();
                    }
                }
                break;

            case CMARK_NODE_ITEM:
                if (entering) {
                    startParagraph(state, MarkdownBlockType::ListItem);

                    // Add list marker
                    if (!state.listStack.empty()) {
                        auto& ls = state.listStack.top();
                        if (ls.ordered) {
                            char marker[16];
                            snprintf(marker, sizeof(marker), "%d. ", ls.index);
                            addText(state, marker);
                            ls.index++;
                        } else {
                            addText(state, theme.bulletMarker.c_str());
                        }
                    }
                } else {
                    finishParagraph(state);
                }
                break;

            case CMARK_NODE_THEMATIC_BREAK:
                if (entering) {
                    MarkdownBlock block;
                    block.type = MarkdownBlockType::ThematicBreak;
                    block.marginTop = theme.hrMargin;
                    block.marginBottom = theme.hrMargin;
                    state.blocks.push_back(std::move(block));
                }
                break;

            case CMARK_NODE_TEXT: {
                const char* literal = cmark_node_get_literal(node);
                if (literal) {
                    addText(state, literal);
                }
                break;
            }

            case CMARK_NODE_SOFTBREAK:
                addText(state, " ");
                break;

            case CMARK_NODE_LINEBREAK:
                addText(state, "\n");
                break;

            case CMARK_NODE_CODE: {
                if (entering) {
                    auto current = state.currentStyle();
                    current.code = true;
                    state.styleStack.push(current);

                    const char* literal = cmark_node_get_literal(node);
                    if (literal) {
                        addText(state, literal);
                    }

                    state.styleStack.pop();
                }
                break;
            }

            case CMARK_NODE_EMPH:
                if (entering) {
                    auto current = state.currentStyle();
                    current.italic = true;
                    state.styleStack.push(current);
                } else {
                    if (!state.styleStack.empty()) {
                        state.styleStack.pop();
                    }
                }
                break;

            case CMARK_NODE_STRONG:
                if (entering) {
                    auto current = state.currentStyle();
                    current.bold = true;
                    state.styleStack.push(current);
                } else {
                    if (!state.styleStack.empty()) {
                        state.styleStack.pop();
                    }
                }
                break;

            case CMARK_NODE_LINK:
                if (entering) {
                    auto current = state.currentStyle();
                    current.link = true;
                    current.linkUrl = cmark_node_get_url(node) ? cmark_node_get_url(node) : "";
                    state.styleStack.push(current);
                    // Track link start position
                    state.currentLinkStart = state.textPosition;
                } else {
                    // Record the link range for later bounds extraction
                    if (!state.styleStack.empty()) {
                        auto& style = state.styleStack.top();
                        if (style.link && !style.linkUrl.empty()) {
                            RenderState::PendingLink pending;
                            pending.url = style.linkUrl;
                            pending.startPos = state.currentLinkStart;
                            pending.endPos = state.textPosition;
                            state.pendingLinks.push_back(std::move(pending));
                        }
                        state.styleStack.pop();
                    }
                }
                break;

            case CMARK_NODE_IMAGE:
                // Images are not rendered as text, skip for now
                // Could add placeholder text like [Image: alt text]
                if (entering) {
                    const char* title = cmark_node_get_title(node);
                    if (title && title[0]) {
                        addText(state, "[Image: ");
                        addText(state, title);
                        addText(state, "]");
                    }
                }
                break;

            case CMARK_NODE_HTML_INLINE:
            case CMARK_NODE_HTML_BLOCK:
                // Skip HTML for now
                break;

            default:
                break;
        }
    }
};

MarkdownRenderer::MarkdownRenderer(const MarkdownTheme& theme)
    : impl_(std::make_unique<Impl>()) {
    impl_->theme = theme;
}

MarkdownRenderer::~MarkdownRenderer() = default;

MarkdownRenderer::MarkdownRenderer(MarkdownRenderer&&) noexcept = default;
MarkdownRenderer& MarkdownRenderer::operator=(MarkdownRenderer&&) noexcept = default;

std::vector<MarkdownBlock> MarkdownRenderer::render(std::string_view markdown, float width) {
    // Parse markdown with cmark
    cmark_node* doc = cmark_parse_document(
        markdown.data(),
        markdown.size(),
        CMARK_OPT_DEFAULT
    );

    if (!doc) {
        return {};
    }

    // Traverse AST and build blocks
    Impl::RenderState state;
    state.width = width;

    cmark_iter* iter = cmark_iter_new(doc);
    cmark_event_type evType;

    while ((evType = cmark_iter_next(iter)) != CMARK_EVENT_DONE) {
        cmark_node* node = cmark_iter_get_node(iter);
        impl_->processNode(state, node, evType);
    }

    cmark_iter_free(iter);
    cmark_node_free(doc);

    return std::move(state.blocks);
}

float MarkdownRenderer::paint(SkCanvas* canvas, std::string_view markdown,
                               float x, float y, float width) {
    auto blocks = render(markdown, width);
    return paintBlocks(canvas, blocks, x, y);
}

float MarkdownRenderer::paint(Canvas2D& ctx, std::string_view markdown,
                               float x, float y, float width) {
    return paint(ctx.skCanvas(), markdown, x, y, width);
}

float MarkdownRenderer::paintBlocks(SkCanvas* canvas, const std::vector<MarkdownBlock>& blocks,
                                     float x, float y) {
    float currentY = y;

    for (const auto& block : blocks) {
        currentY += block.marginTop;

        if (block.type == MarkdownBlockType::ThematicBreak) {
            // Draw horizontal rule
            SkPaint paint;
            paint.setColor(impl_->theme.hrColor);
            paint.setStyle(SkPaint::kFill_Style);
            canvas->drawRect(
                SkRect::MakeXYWH(x, currentY, 100, impl_->theme.hrThickness),
                paint
            );
            currentY += impl_->theme.hrThickness;
        } else if (block.paragraph) {
            float blockX = x + block.indentLeft;
            float blockY = currentY;

            // Draw background if present
            if (block.backgroundColor != 0) {
                SkPaint bgPaint;
                bgPaint.setColor(block.backgroundColor);
                bgPaint.setStyle(SkPaint::kFill_Style);
                canvas->drawRect(
                    SkRect::MakeXYWH(
                        blockX - block.backgroundPadding,
                        blockY,
                        block.paragraph->width() + block.backgroundPadding * 2,
                        block.paragraph->height() + block.backgroundPadding * 2
                    ),
                    bgPaint
                );
                blockY += block.backgroundPadding;
            }

            // Draw blockquote border
            if (block.type == MarkdownBlockType::BlockQuote ||
                (block.type == MarkdownBlockType::Paragraph && block.indentLeft > 0)) {
                SkPaint borderPaint;
                borderPaint.setColor(impl_->theme.blockquoteBorder);
                borderPaint.setStyle(SkPaint::kFill_Style);
                canvas->drawRect(
                    SkRect::MakeXYWH(
                        x,
                        currentY,
                        impl_->theme.blockquoteBorderWidth,
                        block.paragraph->height()
                    ),
                    borderPaint
                );
            }

            block.paragraph->paint(canvas, blockX, blockY);
            currentY += block.paragraph->height() + block.backgroundPadding * 2;
        }

        currentY += block.marginBottom;
    }

    return currentY - y;
}

const MarkdownTheme& MarkdownRenderer::theme() const {
    return impl_->theme;
}

void MarkdownRenderer::setTheme(const MarkdownTheme& theme) {
    impl_->theme = theme;
}

float calculateMarkdownHeight(const std::vector<MarkdownBlock>& blocks) {
    float height = 0;
    for (const auto& block : blocks) {
        height += block.totalHeight();
    }
    return height;
}

const std::string* hitTestLink(const std::vector<MarkdownBlock>& blocks,
                               float x, float y,
                               float blockX, float blockY) {
    float currentY = blockY;

    for (const auto& block : blocks) {
        currentY += block.marginTop;

        // Check if point is within this block's vertical range
        float blockHeight = block.paragraph ? block.paragraph->height() : 0;
        if (y >= currentY && y < currentY + blockHeight) {
            // Adjust coordinates relative to block content
            float localX = x - blockX - block.indentLeft;
            float localY = y - currentY;

            // Check against link regions
            for (const auto& link : block.links) {
                if (link.contains(localX, localY)) {
                    return &link.url;
                }
            }
        }

        currentY += blockHeight + block.marginBottom;
    }

    return nullptr;
}

} // namespace mgfx

#endif // MGFX_HAS_SKPARAGRAPH
