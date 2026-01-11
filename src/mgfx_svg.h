#pragma once

/**
 * @ingroup Resources
 * @file mgfx_svg.h
 * @brief SVG document loading and rendering
 */

#include "mgfx_types.h"

#include <memory>
#include <string_view>

// Forward declarations - Skia types
class SkCanvas;
class SkSVGDOM;
template <typename T> class sk_sp;

namespace mgfx {

class ResourceManager;

/**
 * SVG document wrapper around SkSVGDOM.
 *
 * Provides convenient loading and rendering of SVG files with automatic
 * integration into the mgfx resource system.
 *
 * Example usage:
 * @code
 * mgfx::ResourceManager resources;
 * auto svg = resources.loadSVG("res://icons/logo.svg");
 *
 * // In render callback:
 * mgfx::Canvas2D ctx(canvas);
 * ctx.drawSVG(svg, 10, 10);           // Draw at position
 * ctx.drawSVG(svg, 10, 10, 100, 100); // Draw with specific size
 * @endcode
 */
class MGFX_API SVGDocument {
public:
    SVGDocument();
    ~SVGDocument();

    // Non-copyable
    SVGDocument(const SVGDocument&) = delete;
    SVGDocument& operator=(const SVGDocument&) = delete;

    // Movable
    SVGDocument(SVGDocument&&) noexcept;
    SVGDocument& operator=(SVGDocument&&) noexcept;

    /**
     * Create an SVGDocument from SVG string content.
     *
     * @param svgContent The SVG markup string
     * @return SVGDocument, or empty document on failure
     */
    static SVGDocument MakeFromString(std::string_view svgContent);

    /**
     * Check if the document is valid (successfully loaded).
     */
    explicit operator bool() const;

    /**
     * Set the container size for responsive SVGs.
     *
     * This is used to resolve the initial viewport when the root SVG
     * width/height are specified in relative units (e.g., percentages).
     * If the root dimensions are in absolute units, this has no effect.
     *
     * @param width Container width in pixels
     * @param height Container height in pixels
     */
    void setContainerSize(float width, float height);

    /**
     * Get the intrinsic width of the SVG.
     *
     * Returns the width as specified in the SVG's root element.
     * For relative widths (e.g., "100%"), returns 0.
     *
     * @return Intrinsic width in pixels, or 0 if relative
     */
    float intrinsicWidth() const;

    /**
     * Get the intrinsic height of the SVG.
     *
     * Returns the height as specified in the SVG's root element.
     * For relative heights (e.g., "100%"), returns 0.
     *
     * @return Intrinsic height in pixels, or 0 if relative
     */
    float intrinsicHeight() const;

    /**
     * Get the container width.
     *
     * If setContainerSize() was called, returns that width.
     * Otherwise, returns the intrinsic width.
     *
     * @return Container width in pixels
     */
    float containerWidth() const;

    /**
     * Get the container height.
     *
     * If setContainerSize() was called, returns that height.
     * Otherwise, returns the intrinsic height.
     *
     * @return Container height in pixels
     */
    float containerHeight() const;

    /**
     * Render the entire SVG to a canvas.
     *
     * The SVG is rendered at the canvas origin (0, 0).
     * Use canvas transformations to position the SVG.
     *
     * @param canvas Target SkCanvas
     */
    void render(SkCanvas* canvas) const;

    /**
     * Access the underlying SkSVGDOM for advanced operations.
     *
     * Use this to access features not exposed by SVGDocument:
     * - findNodeById() to access specific elements
     * - renderNode() to render specific subtrees
     * - getRoot() to access the root SVG element
     *
     * @return Raw pointer to SkSVGDOM, or nullptr if invalid
     */
    SkSVGDOM* skSVGDOM() const;

    /**
     * Get a reference-counted pointer to the underlying SkSVGDOM.
     * Consumer must include Skia headers to use the return type.
     *
     * @return sk_sp<SkSVGDOM>, or empty if invalid
     */
    sk_sp<SkSVGDOM> skSVGDOMRef() const;

private:
    friend class ResourceManager;
    explicit SVGDocument(sk_sp<SkSVGDOM> dom);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
