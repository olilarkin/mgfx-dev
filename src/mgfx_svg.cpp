#include "mgfx_svg.h"

#include "modules/svg/include/SkSVGDOM.h"
#include "modules/svg/include/SkSVGSVG.h"
#include "modules/svg/include/SkSVGRenderContext.h"
#include "include/core/SkStream.h"

namespace mgfx {

SVGDocument::SVGDocument() = default;

SVGDocument::SVGDocument(sk_sp<SkSVGDOM> dom)
    : dom_(std::move(dom)) {}

SVGDocument::~SVGDocument() = default;

SVGDocument::SVGDocument(SVGDocument&&) noexcept = default;
SVGDocument& SVGDocument::operator=(SVGDocument&&) noexcept = default;

SVGDocument SVGDocument::MakeFromString(std::string_view svgContent) {
    if (svgContent.empty()) {
        return SVGDocument();
    }

    SkMemoryStream stream(svgContent.data(), svgContent.size());
    sk_sp<SkSVGDOM> dom = SkSVGDOM::MakeFromStream(stream);
    if (!dom) {
        return SVGDocument();
    }

    return SVGDocument(std::move(dom));
}

SVGDocument::operator bool() const {
    return dom_ != nullptr;
}

void SVGDocument::setContainerSize(float width, float height) const {
    if (dom_) {
        dom_->setContainerSize(SkSize::Make(width, height));
    }
}

float SVGDocument::intrinsicWidth() const {
    if (!dom_ || !dom_->getRoot()) {
        return 0.0f;
    }
    return dom_->getRoot()->intrinsicSize(SkSVGLengthContext(SkSize::MakeEmpty())).width();
}

float SVGDocument::intrinsicHeight() const {
    if (!dom_ || !dom_->getRoot()) {
        return 0.0f;
    }
    return dom_->getRoot()->intrinsicSize(SkSVGLengthContext(SkSize::MakeEmpty())).height();
}

SkSize SVGDocument::containerSize() const {
    if (!dom_) {
        return SkSize::MakeEmpty();
    }
    return dom_->containerSize();
}

void SVGDocument::render(SkCanvas* canvas) const {
    if (dom_ && canvas) {
        dom_->render(canvas);
    }
}

SkSVGDOM* SVGDocument::skSVGDOM() const {
    return dom_.get();
}

sk_sp<SkSVGDOM> SVGDocument::skSVGDOMRef() const {
    return dom_;
}

} // namespace mgfx
