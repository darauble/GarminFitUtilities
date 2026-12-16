#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/graphics.h>
#include <cstdint>
#include <vector>

namespace GuiUtils {
    // Get product display string: "Product Name (ID)" if name is in favorites, otherwise just "ID"
    wxString GetProductDisplayString(uint16_t productId);

    // Get contrasting text color (white or black) for given background color
    // Uses WCAG relative luminance algorithm for accessibility
    wxColour GetContrastingTextColor(const wxColour& backgroundColor);

    // Fills `rect` (clipped to a rounded rectangle of `cornerRadius`) with a 45-degree
    // diagonal stripe pattern cycling through `colors`, each `stripeWidth` DIP wide.
    // Pass a non-null `gc` when available (preferred, gives rounded-rect clipping);
    // falls back to a plain wxDC with a rectangular (non-rounded) clip when gc is null.
    void DrawDiagonalStripes(wxGraphicsContext* gc, wxDC& dc, const wxRect& rect,
                              int cornerRadius, const std::vector<wxColour>& colors,
                              int stripeWidth);
}