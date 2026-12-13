#include "mgfx_svg.h"

#include "modules/svg/include/SkSVGDOM.h"
#include "modules/svg/include/SkSVGSVG.h"
#include "modules/svg/include/SkSVGRenderContext.h"
#include "include/core/SkStream.h"

namespace mgfx {

struct SVGDocument::Impl {
    sk_sp<SkSVGDOM> dom;
};

SVGDocument::SVGDocument() : impl_(std::make_unique<Impl>()) {}

SVGDocument::SVGDocument(sk_sp<SkSVGDOM> dom)
    : impl_(std::make_unique<Impl>()) {
    impl_->dom = std::move(dom);
}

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
    return impl_ && impl_->dom != nullptr;
}

void SVGDocument::setContainerSize(float width, float height) {
    if (impl_ && impl_->dom) {
        impl_->dom->setContainerSize(SkSize::Make(width, height));
    }
}

float SVGDocument::intrinsicWidth() const {
    if (!impl_ || !impl_->dom || !impl_->dom->getRoot()) {
        return 0.0f;
    }
    return impl_->dom->getRoot()->intrinsicSize(SkSVGLengthContext(SkSize::MakeEmpty())).width();
}

float SVGDocument::intrinsicHeight() const {
    if (!impl_ || !impl_->dom || !impl_->dom->getRoot()) {
        return 0.0f;
    }
    return impl_->dom->getRoot()->intrinsicSize(SkSVGLengthContext(SkSize::MakeEmpty())).height();
}

float SVGDocument::containerWidth() const {
    if (!impl_ || !impl_->dom) {
        return 0.0f;
    }
    return impl_->dom->containerSize().width();
}

float SVGDocument::containerHeight() const {
    if (!impl_ || !impl_->dom) {
        return 0.0f;
    }
    return impl_->dom->containerSize().height();
}

void SVGDocument::render(SkCanvas* canvas) const {
    if (impl_ && impl_->dom && canvas) {
        impl_->dom->render(canvas);
    }
}

SkSVGDOM* SVGDocument::skSVGDOM() const {
    return impl_ ? impl_->dom.get() : nullptr;
}

sk_sp<SkSVGDOM> SVGDocument::skSVGDOMRef() const {
    return impl_ ? impl_->dom : nullptr;
}

} // namespace mgfx
