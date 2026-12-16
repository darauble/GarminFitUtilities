#include "GuiUtils.hpp"
#include "SettingsManager.hpp"
#include "../../core/ActivityDisplayBuilder.hpp"
#include <cmath>
#include <memory>

namespace GuiUtils {

wxString GetProductDisplayString(uint16_t productId) {
    // Delegate to the wx-free core so the GUI and TUI format products identically.
    return wxString::FromUTF8(darauble::core::ActivityDisplayBuilder::GetProductDisplayString(productId));
}

wxColour GetContrastingTextColor(const wxColour& backgroundColor) {
    // Extract RGB components (0-255)
    double r = backgroundColor.Red() / 255.0;
    double g = backgroundColor.Green() / 255.0;
    double b = backgroundColor.Blue() / 255.0;

    // Apply gamma correction (WCAG 2.0 formula)
    auto gammaCorrect = [](double channel) {
        if (channel <= 0.03928) {
            return channel / 12.92;
        } else {
            return std::pow((channel + 0.055) / 1.055, 2.4);
        }
    };

    double rLinear = gammaCorrect(r);
    double gLinear = gammaCorrect(g);
    double bLinear = gammaCorrect(b);

    // Calculate relative luminance (ITU-R BT.709)
    // Coefficients account for human perception (more sensitive to green)
    double luminance = 0.2126 * rLinear + 0.7152 * gLinear + 0.0722 * bLinear;

    // Return white text for dark backgrounds, black text for light backgrounds
    return (luminance < 0.5) ? *wxWHITE : *wxBLACK;
}

void DrawDiagonalStripes(wxGraphicsContext* gc, wxDC& dc, const wxRect& rect,
                          int cornerRadius, const std::vector<wxColour>& colors,
                          int stripeWidth) {
    if (colors.empty() || stripeWidth <= 0) {
        return;
    }

    // wxGraphicsContext::Clip() only accepts a plain rect or a wxRegion (no rounded-rect
    // path clipping in this wx version), so the stripe fill is clipped to a plain rect;
    // cornerRadius is accepted for API symmetry with the solid-fill path but unused here.
    (void)cornerRadius;
    // Never ResetClip()/DestroyClippingRegion() here: on GTK3 a paint DC is clipped
    // to the window (and the damaged area) by cairo, and resetting the clip removes
    // that too, so everything drawn afterwards could land over other controls (seen
    // in the scrolled calendar). Save the state and restore the previous clip.
    std::unique_ptr<wxDCClipper> dcClip;
    if (gc) {
        gc->PushState();
        gc->Clip(rect.x, rect.y, rect.width, rect.height);
    } else {
        dcClip = std::make_unique<wxDCClipper>(dc, rect);
    }

    // 45-degree stripes: iterate diagonal offsets covering the rect's bounding box plus
    // overhang (= rect.height) on both ends so stripes fully cover the corners.
    int span = rect.width + rect.height;
    int stripeIndex = 0;
    int penWidth = stripeWidth + 1;  // +1 avoids antialiased gaps between adjacent stripes

    for (int offset = -rect.height; offset < span; offset += stripeWidth) {
        wxColour color = colors[stripeIndex % colors.size()];
        wxPoint p1(rect.x + offset, rect.y + rect.height);
        wxPoint p2(rect.x + offset + rect.height, rect.y);

        if (gc) {
            gc->SetPen(wxPen(color, penWidth));
            gc->StrokeLine(p1.x, p1.y, p2.x, p2.y);
        } else {
            dc.SetPen(wxPen(color, penWidth));
            dc.DrawLine(p1, p2);
        }

        stripeIndex++;
    }

    if (gc) {
        gc->PopState();
    }
    // dcClip restores the previous clipping region when it goes out of scope.
}

} // namespace GuiUtils