#include "TrackPreviewPanel.hpp"

#include <wx/dcbuffer.h>
#include <wx/graphics.h>

#include <algorithm>
#include <cmath>

using darauble::GeoPoint;

namespace {

const wxColour LINE_COLOR(30, 120, 200);
const wxColour BACKGROUND_COLOR(170, 170, 170);
const wxColour START_COLOR(40, 160, 60);
const wxColour END_COLOR(200, 40, 40);
const wxColour TEXT_COLOR(100, 100, 100);

// 1, 2 or 5 times a power of ten, not above `value`.
double niceFloor(double value) {
    if (value <= 0) return 0;
    double magnitude = std::pow(10.0, std::floor(std::log10(value)));
    double scaled = value / magnitude;
    return (scaled >= 5 ? 5 : scaled >= 2 ? 2 : 1) * magnitude;
}

}

TrackPreviewPanel::TrackPreviewPanel(wxWindow* parent) :
    wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(FromDIP(wxSize(260, 220)));

    Bind(wxEVT_PAINT, &TrackPreviewPanel::OnPaint, this);
    Bind(wxEVT_SIZE, &TrackPreviewPanel::OnSize, this);
}

void TrackPreviewPanel::SetTracks(const std::vector<GeoPoint>& main, const std::vector<GeoPoint>& background) {
    m_main = main;
    m_background = background;
    Refresh();
}

void TrackPreviewPanel::SetMessage(const wxString& message) {
    m_message = message;
    Refresh();
}

void TrackPreviewPanel::OnSize(wxSizeEvent& event) {
    Refresh();
    event.Skip();
}

void TrackPreviewPanel::OnPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(GetBackgroundColour()));
    dc.Clear();

    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));

    if (!gc) return;

    wxFont small = GetFont().Smaller();
    gc->SetFont(small, TEXT_COLOR);

    wxSize size = GetClientSize();
    int margin = FromDIP(14);

    // A thin frame, so that the empty area reads as a drawing area.
    gc->SetPen(wxPen(wxColour(220, 220, 220), 1));
    gc->SetBrush(*wxTRANSPARENT_BRUSH);
    gc->DrawRectangle(0, 0, size.GetWidth() - 1, size.GetHeight() - 1);

    if (m_main.empty() && m_background.empty()) {
        gc->DrawText(m_message.IsEmpty() ? wxString("No track") : m_message, margin, margin);
        return;
    }

    // Longitudes relative to the first point, so that a track over the date line stays whole.
    const GeoPoint& ref = !m_main.empty() ? m_main.front() : m_background.front();
    auto lonOf = [&](const GeoPoint& p) { return ref.lon + std::remainder(p.lon - ref.lon, 360.0); };

    double minLat = 1e9, maxLat = -1e9, minLon = 1e9, maxLon = -1e9;

    for (const auto* track : {&m_main, &m_background}) {
        for (const auto& p : *track) {
            if (!p.valid()) continue;
            double lon = lonOf(p);
            minLat = std::min(minLat, p.lat);
            maxLat = std::max(maxLat, p.lat);
            minLon = std::min(minLon, lon);
            maxLon = std::max(maxLon, lon);
        }
    }

    if (minLat > maxLat) return;

    double midLat = (minLat + maxLat) / 2.0;
    double kx = std::max(std::cos(midLat * M_PI / 180.0), 1e-3);
    double width = std::max((maxLon - minLon) * kx, 1e-7);
    double height = std::max(maxLat - minLat, 1e-7);
    double availW = std::max(10, size.GetWidth() - 2 * margin);
    double availH = std::max(10, size.GetHeight() - 2 * margin - FromDIP(14));   // room for the scale bar
    double scale = std::min(availW / width, availH / height);   // pixels per degree of latitude
    double offX = margin + (availW - width * scale) / 2.0;
    double offY = margin + (availH - height * scale) / 2.0;

    auto px = [&](const GeoPoint& p) { return offX + (lonOf(p) - minLon) * kx * scale; };
    auto py = [&](const GeoPoint& p) { return offY + (maxLat - p.lat) * scale; };

    auto stroke = [&](const std::vector<GeoPoint>& track, const wxPen& pen) {
        wxGraphicsPath path = gc->CreatePath();
        bool open = false;

        for (const auto& p : track) {
            if (!p.valid()) {
                open = false;
                continue;
            }

            if (!open) {
                path.MoveToPoint(px(p), py(p));
                open = true;
            } else {
                path.AddLineToPoint(px(p), py(p));
            }
        }

        gc->SetPen(pen);
        gc->StrokePath(path);
    };

    stroke(m_background, wxPen(BACKGROUND_COLOR, std::max(1, FromDIP(1)), wxPENSTYLE_DOT));
    stroke(m_main, wxPen(LINE_COLOR, std::max(2, FromDIP(2))));

    const auto& markers = !m_main.empty() ? m_main : m_background;
    double r = FromDIP(4);

    gc->SetPen(*wxWHITE_PEN);
    gc->SetBrush(wxBrush(END_COLOR));
    gc->DrawEllipse(px(markers.back()) - r, py(markers.back()) - r, 2 * r, 2 * r);
    gc->SetBrush(wxBrush(START_COLOR));
    gc->DrawEllipse(px(markers.front()) - r, py(markers.front()) - r, 2 * r, 2 * r);

    // Scale bar: about a quarter of the width.
    double metersPerPixel = (M_PI / 180.0) * 6371000.0 / scale;
    double meters = niceFloor(metersPerPixel * size.GetWidth() / 4.0);

    if (meters > 0) {
        double len = meters / metersPerPixel;
        double x0 = margin, y0 = size.GetHeight() - FromDIP(8);
        wxString label = meters >= 1000 ? wxString::Format("%g km", meters / 1000.0) : wxString::Format("%g m", meters);

        gc->SetPen(wxPen(TEXT_COLOR, 1));
        gc->StrokeLine(x0, y0, x0 + len, y0);
        gc->StrokeLine(x0, y0 - FromDIP(3), x0, y0);
        gc->StrokeLine(x0 + len, y0 - FromDIP(3), x0 + len, y0);

        double w, h;
        gc->GetTextExtent(label, &w, &h);
        gc->DrawText(label, x0 + len + FromDIP(4), y0 - h + FromDIP(2));
    }
}
